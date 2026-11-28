#include "war3_live_link.h"
#include "war3_live_transport.h"
#include "../hooks/war3_jass_command_bridge.h"
#include "../game/war3_camera_limits.h"
#include "../japi/war3_japi_v1.h"
#include "../war3.h"
#include "../../d3d9_war3_settings.h"
#include "../../d3d9_war3_debug.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <map>
#include <iterator>
#include <functional>

namespace dxvk::war3::tools::livelink {
namespace {
using Json = LiveTransport::Json;
struct WorldView {
  std::array<float,16> view{}, projection{};
  uint64_t serial{};
  uint32_t x{}, y{}, width{}, height{}, windowWidth{}, windowHeight{};
};
struct Object { std::string kind; int32_t handle; };
struct Session {
  LiveTransport pipe;
  std::mutex viewMutex;
  WorldView frame;
  // Everything below is owned by the game thread.
  std::map<std::string,Object> objects;
  std::map<size_t,std::function<void(War3RenderSettings&)>> undo;
  bool clockTouched = false, hello = false, welcome = false, epochPending = false;
  bool cleanupPending = false;
  uint64_t connection = 0, epoch = 1;
  ULONGLONG lastSample = 0;
  uint64_t sampledFrame = 0;
  Json lastState;
};
// Match the control server's process lifetime. Never join under the loader lock.
Session* session() { static auto* value = new Session; return value; }
std::atomic<bool> started{false};

constexpr std::string_view allowedCommands[] = {
  "pointLight.create","pointLight.destroy","pointLight.setPosition","pointLight.setEnabled",
  "pointLight.setRadius","pointLight.setColorIntensity","pointLight.setShadowEnabled","pointLight.setShadowConfig",
  "localFog.createSphere","localFog.setPosition","localFog.setDensity","localFog.setSphereRadius","localFog.destroy",
  "sun.setEnabled","sun.setDirection","sun.setColorIntensity","csm.setEnabled","csm.setLayout",
  "dayNight.setEnabled","lightingClock.holdTime","lightingClock.setMode","lightingCycle.setCelestialMotionEnabled"
};

bool allowed(std::string_view name) {
  return std::find(std::begin(allowedCommands),std::end(allowedCommands),name)!=std::end(allowedCommands);
}
bool idValid(const std::string& id) {
  if (id.empty() || (id.size()>1 && id.front()=='0')) return false;
  uint64_t n;
  const auto end = id.data()+id.size();
  const auto r = std::from_chars(id.data(), end, n);
  return r.ec == std::errc{} && r.ptr == end;
}
std::string commandName(const std::string& line) {
  constexpr std::string_view prefix = "warvk:v1;";
  if (line.size()>512 || line.compare(0,prefix.size(),prefix)) return {};
  return line.substr(prefix.size(),line.find(';',prefix.size())-prefix.size());
}
bool creates(const std::string& n) { return n=="localFog.createSphere" || n=="pointLight.create"; }
bool destroys(const std::string& n) { return n=="localFog.destroy" || n=="pointLight.destroy"; }

template<class Field> void remember(Session& s,const War3RenderSettings& before,Field field) {
  const auto& original = field(before);
  const size_t offset = reinterpret_cast<const char*>(&original)-reinterpret_cast<const char*>(&before);
  s.undo.try_emplace(offset, [value=original,field](War3RenderSettings& current) { field(current)=value; });
}
void rememberFields(Session& s,const std::string& n,const War3RenderSettings& before) {
#define SAVE(member) remember(s,before,[](auto& settings)->auto& { return settings.member; })
  if (n=="sun.setEnabled") SAVE(sun.enabled);
  if (n=="sun.setDirection") SAVE(sun.direction);
  if (n=="sun.setColorIntensity") { SAVE(sun.color); SAVE(sun.intensity); }
  if (n=="csm.setEnabled") SAVE(shadows.enabled);
  if (n=="csm.setLayout") { SAVE(shadows.csm.cascadeCount); SAVE(shadows.csm.maxDistance); }
  if (n=="pointLight.setShadowConfig") {
    SAVE(shadows.pointShadowBias); SAVE(shadows.pointShadowResolution);
    SAVE(shadows.pointLightsEnabled); SAVE(shadows.pointShadowEnabled);
  }
  if (n=="dayNight.setEnabled") {
    SAVE(dayNight.enabled); SAVE(dayNight.celestialMotionEnabled); SAVE(dayNight.timeColorGradingEnabled);
    s.clockTouched = true;
  }
  if (n=="lightingClock.holdTime") SAVE(dayNight.renderTimeHours);
  if (n=="lightingClock.holdTime" || n=="lightingClock.setMode") { SAVE(dayNight.clockMode); s.clockTouched=true; }
  if (n=="lightingCycle.setCelestialMotionEnabled") SAVE(dayNight.celestialMotionEnabled);
#undef SAVE
}
bool reset(Session& s, bool retiringMap = false) {
  for (auto it = s.objects.begin(); it != s.objects.end();) {
    const auto reply = japi::Dispatch(japi::Carrier::Preloader,
        "warvk:v1;"+it->second.kind+".destroy;d:"+std::to_string(it->second.handle));
    if (reply.ok() || retiringMap) it = s.objects.erase(it);
    else ++it;
  }
  if (!s.undo.empty()) {
    auto current = GetMutableSettings();
    if (current) {
      for (const auto& field : s.undo) field.second(*current);
      if (s.clockTouched && ++current->dayNight.clockRevision==0) ++current->dayNight.clockRevision;
      s.undo.clear();
      s.clockTouched=false;
    }
  }
  game::RestoreEditorCameraLimits();
  s.lastState=nullptr;
  s.sampledFrame=0;
  s.cleanupPending=!s.objects.empty() || !s.undo.empty();
  return !s.cleanupPending;
}
Json issue(std::string message) { return {{"ok",false},{"error",std::move(message)}}; }
Json execute(Session& s,const Json& entry) {
  if (!entry.is_object() || !entry.contains("command") || !entry.at("command").is_string())
    return issue("expected a command string");
  std::string line = entry.at("command");
  const std::string n = commandName(line);
  if (!allowed(n)) return issue("command outside W1");
  const auto kind = n.substr(0,n.find('.'));
  const bool managed = kind=="pointLight" || kind=="localFog";
  const std::string id = entry.value("id",std::string("0"));
  if (!idValid(id) || (managed && id=="0")) return issue("expected decimal object id");
  auto object = s.objects.find(id);
  if (managed && creates(n)) {
    if (object!=s.objects.end()) return issue("object already exists");
  } else if (managed) {
    if (object==s.objects.end() || object->second.kind!=kind) return issue("unknown object id or kind");
    const size_t first = line.find(';',9), next = line.find(';',first==line.npos ? first : first+1);
    if (first==line.npos || line.substr(first+1,next-first-1)!="d:"+id)
      return issue("object argument differs from entry id");
    line.replace(first+1,next-first-1,"d:"+std::to_string(object->second.handle));
  }
  japi::Carrier carrier;
  if (!japi::CommandCarrier(n,carrier)) return issue("unknown command");
  const bool mailbox = !managed || n=="pointLight.setShadowConfig";
  War3RenderSettings before;
  if (mailbox && !GetSettingsSnapshot(before)) return issue("settings unavailable");
  const auto result = japi::Dispatch(carrier,line);
  if (!result.ok()) return issue(japi::GetErrorText(result.error));
  Json response={{"ok",true},{"id",id}};
  if (creates(n)) {
    s.objects.emplace(id,Object{kind,result.integer});
    response["warvkId"]=result.integer;
  }
  if (destroys(n)) s.objects.erase(object);
  if (mailbox) rememberFields(s,n,before);
  return response;
}

void send(Session& s,Json result) {
  result["mapEpoch"]=s.epoch;
  if (result["type"]=="ack" || result["type"]=="welcome") {
    War3RenderSettings settings;
    if (GetSettingsSnapshot(settings)) {
      result["celestialMotionEnabled"]=settings.dayNight.celestialMotionEnabled;
      result["timeColorGradingEnabled"]=settings.dayNight.timeColorGradingEnabled;
    }
  }
  s.pipe.reply(s.connection,result);
}
WorldView currentView(Session& s) {
  std::lock_guard<std::mutex> guard(s.viewMutex);
  return s.frame;
}
void greet(Session& s) {
  const auto v=currentView(s);
  if (!s.hello || s.welcome || !v.width) return;
  if (s.epochPending) {
    send(s,{{"type","epoch"},{"width",v.windowWidth},{"height",v.windowHeight}});
    s.epochPending=false;
  } else {
    send(s,{{"type","welcome"},{"version",1},{"gamePid",GetCurrentProcessId()},
            {"width",v.windowWidth},{"height",v.windowHeight}});
  }
  s.welcome=true;
}
void cameraState(Session& s) {
  if (!s.welcome || GetTickCount64()-s.lastSample<100) return;
  s.lastSample=GetTickCount64();
  const auto v=currentView(s);
  if (!v.width || v.serial==s.sampledFrame) return;
  s.sampledFrame=v.serial;
  const auto c=hooks::SnapshotJassCamera(true);
  if (!c.invoked) return;
  Json out={{"type","cameraState"},{"view",v.view},{"projection",v.projection},
    {"viewport",{v.x,v.y,v.width,v.height}},{"width",v.windowWidth},{"height",v.windowHeight},
    {"targetX",c.targetX},{"targetY",c.targetY},{"targetZ",c.targetZ},{"targetDistance",c.targetDistance},
    {"nearZ",c.nearZ},{"farZ",c.farZ},{"fieldOfView",c.fieldOfView},{"angleOfAttack",c.angleOfAttack},
    {"rotation",c.rotation},{"roll",c.roll},{"zOffset",c.zOffset}};
  if (out!=s.lastState) { s.lastState=out; send(s,std::move(out)); }
}
Json camera(const Json& m) {
  auto number=[&](const char* key) {
    const float v=m.at(key).get<float>();
    if (!std::isfinite(v)) throw std::invalid_argument(key);
    return v;
  };
  const float x=number("targetX"), y=number("targetY"), dist=number("targetDistance"),
    angle=number("angleOfAttack"), rot=number("rotation"), fov=number("fieldOfView"),
    farZ=number("farZ"), roll=number("roll"), z=number("zOffset"), aspect=number("aspect");
  if (std::abs(x)>1e6f || std::abs(y)>1e6f || std::abs(z)>4096 || aspect<=0 ||
      std::abs(angle)>3600 || std::abs(rot)>3600 || std::abs(roll)>3600 ||
      fov<=0 || fov>=180 || farZ<100 || dist<100 || farZ>400000 || dist>400000)
    return issue("camera fields outside supported range");
  const float nearZ=m.contains("nearZ")?number("nearZ"):0.f;
  if (m.contains("nearZ") && (nearZ<1 || nearZ>100)) return issue("invalid nearZ");
  if ((nearZ || std::max(farZ,dist)>10000) &&
      !game::SetEditorCameraLimits(std::max(farZ,dist),nearZ)) return issue("camera limits unavailable");
  const auto actual=hooks::ApplyJassCamera(x,y,dist,angle,rot,fov,farZ,roll,z,0,true);
  if (!actual.invoked) return issue(actual.error);
  const auto after=hooks::SnapshotJassCamera(nearZ!=0);
  if (!after.invoked) return issue(after.error);
  Json clipped=Json::array();
  // The target getters still return the previous target until the game's next
  // camera update (seen 11-29 as targetX/targetY "clamped" for an in-bounds
  // (0,0)), so the target is checked against the map's camera bounds instead.
  float minX=0, minY=0, maxX=0, maxY=0;
  std::string boundsError;
  if (hooks::GetJassCameraBounds(minX,minY,maxX,maxY,boundsError)) {
    if (std::abs(x-std::clamp(x,minX,maxX))>1) clipped.push_back("targetX");
    if (std::abs(y-std::clamp(y,minY,maxY))>1) clipped.push_back("targetY");
  } else {
    static bool logged=false;
    if (!logged) { logged=true; war3dbg::Print("WarVK live link: camera bounds unavailable (%s); target clamping not reported\n",boundsError.c_str()); }
  }
  if (std::abs(dist-after.targetDistance)>1) clipped.push_back("targetDistance");
  if (std::abs(farZ-after.farZ)>1) clipped.push_back("farZ");
  if (nearZ && std::abs(nearZ-after.nearZ)>.01f) clipped.push_back("nearZ");
  if (std::abs(z-after.zOffset)>1) clipped.push_back("zOffset");
  if (std::abs(fov-after.fieldOfView)>.05f) clipped.push_back("fieldOfView");
  if (std::abs(std::remainder(rot-after.rotation,360.f))>.05f) clipped.push_back("rotation");
  if (std::abs(std::remainder(roll-after.roll,360.f))>.05f) clipped.push_back("roll");
  if (std::abs(std::remainder(angle-after.angleOfAttack,360.f))>.05f) clipped.push_back("angleOfAttack");
  return {{"ok",true},{"clamped",clipped}};
}

struct Batch { Json seq, results=Json::array(); };
struct Work { size_t batch,index; Json entry; };
void runBatches(Session& s,std::vector<Batch>& batches,std::vector<Work>& jobs) {
  std::map<std::pair<std::string,std::string>,size_t> last;
  std::vector<bool> skip(jobs.size());
  for (size_t i=0;i<jobs.size();++i) {
    const auto& e=jobs[i].entry;
    if (!e.is_object() || !e.contains("command") || !e["command"].is_string() ||
        (e.contains("id") && !e["id"].is_string())) { last.clear(); continue; }
    const auto n=commandName(e.at("command")), id=e.value("id",std::string("0"));
    // Ordering barriers include commands with overlapping mailbox side effects.
    if (!allowed(n) || creates(n) || destroys(n) || n=="dayNight.setEnabled" ||
        n=="lightingClock.holdTime" || n=="lightingClock.setMode") { last.clear(); continue; }
    const auto key=std::make_pair(id,n);
    auto prior=last.find(key);
    if (prior!=last.end()) skip[prior->second]=true;
    last[key]=i;
  }
  for (size_t i=0;i<jobs.size();++i) {
    auto& job=jobs[i];
    Json result;
    try { result=skip[i]?Json{{"ok",true},{"coalesced",true}}:execute(s,job.entry); }
    catch (const std::exception& e) { result=issue(e.what()); }
    batches[job.batch].results[job.index]=std::move(result);
  }
  for (auto& b:batches) send(s,{{"type","ack"},{"seq",b.seq},{"results",std::move(b.results)}});
  batches.clear(); jobs.clear();
}
void drain(Session& s) {
  auto inbox=s.pipe.take();
  if (s.connection!=inbox.generation) {
    reset(s); s.connection=inbox.generation; s.hello=s.welcome=s.epochPending=false;
  }
  if (s.cleanupPending) reset(s);
  greet(s);
  cameraState(s);
  std::vector<Batch> batches;
  std::vector<Work> jobs;
  Json lastCamera;
  auto flush=[&] {
    runBatches(s,batches,jobs);
    if (!lastCamera.is_null()) {
      Json result;
      s.sampledFrame=currentView(s).serial;
      try { result=camera(lastCamera); } catch (const std::exception& e) { result=issue(e.what()); }
      send(s,{{"type","ack"},{"seq",lastCamera.value("seq",Json(nullptr))},{"results",{result}}});
      lastCamera=nullptr;
    }
  };
  for (const auto& m:inbox.messages) {
    const auto seq=m.value("seq",Json(nullptr));
    const auto type=m.at("type").get<std::string>();
    if (type=="hello" && m.contains("version") && m["version"]==1) { s.hello=true; greet(s); continue; }
    if (s.cleanupPending) {
      send(s,{{"type","ack"},{"seq",seq},{"results",{issue("editor cleanup pending")}}}); continue;
    }
    if (!s.welcome || !m.contains("mapEpoch") || m["mapEpoch"]!=s.epoch) {
      send(s,{{"type","ack"},{"seq",seq},{"results",{issue("welcome and current mapEpoch required")}}}); continue;
    }
    if (type=="batch" && m.contains("entries") && m["entries"].is_array() && m["entries"].size()<=256) {
      const size_t b=batches.size();
      batches.push_back({seq,Json::array()});
      for (const auto& entry : m["entries"]) {
        jobs.push_back({b,batches[b].results.size(),entry});
        batches[b].results.push_back(nullptr);
      }
    } else if (type=="camera") {
      if (!lastCamera.is_null()) send(s,{{"type","ack"},{"seq",lastCamera.value("seq",Json(nullptr))},
                                         {"results",{{{"ok",true},{"coalesced",true}}}}});
      lastCamera=m;
    } else {
      flush();
      Json result;
      try {
        if (type=="reset") { result=reset(s)?Json{{"ok",true}}:issue("editor cleanup pending"); }
        else if (type=="clock" && m.at("hold").is_boolean()) {
          const std::string line=m.at("hold").get<bool>()?
              "warvk:v1;lightingClock.holdTime;r:"+std::to_string(m.at("hours").get<float>()):
              "warvk:v1;lightingClock.setMode;i:0";
          result=execute(s,{{"command",line}});
        } else result=issue("invalid message");
      } catch (const std::exception& e) { result=issue(e.what()); }
      send(s,{{"type","ack"},{"seq",seq},{"results",{result}}});
    }
  }
  flush();
}
}
bool enabled() { return started.load(std::memory_order_acquire); }
void start() { if (!enabled() && LiveTransport::requested() && session()->pipe.start()) started=true; }
void stop() { if (started.exchange(false)) session()->pipe.stop(); }
void pump() {
  if (!enabled()) return;
  static thread_local bool processing = false;
  if (processing) return;
  processing=true;
  struct Finish { bool& active; ~Finish() { active=false; } } finish{processing};
  try {
    auto& s=*session();
    drain(s);
    if (!s.pipe.running() && reset(s)) stop();
  }
  catch(const std::exception& e) { war3dbg::Print("WarVK LiveLink: %s\n",e.what()); }
}
void mapReset() {
  if (!enabled()) return;
  auto& s=*session();
  reset(s,true);
  ++s.epoch;
  { std::lock_guard<std::mutex> guard(s.viewMutex); s.frame={}; }
  s.epochPending |= s.welcome;
  s.welcome=false;
}
void publish(const float* view,const float* proj,uint32_t x,uint32_t y,uint32_t width,uint32_t height,
    uint32_t windowWidth,uint32_t windowHeight) {
  auto& s=*session();
  std::lock_guard<std::mutex> guard(s.viewMutex);
  auto& v=s.frame;
  ++v.serial;
  std::copy_n(view,16,v.view.begin()); std::copy_n(proj,16,v.projection.begin());
  v.x=x; v.y=y; v.width=width; v.height=height; v.windowWidth=windowWidth; v.windowHeight=windowHeight;
}
}
