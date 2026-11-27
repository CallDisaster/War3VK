#include "geometry_observer.h"
#include "../nextgen/nextgen_json.h"
#include "../../d3d9_annotation_wire.h"
#include "../../d3d9_topology.h"
#include <cmath>
#include <iomanip>

namespace warvk::rt {
namespace fs = std::filesystem;
using namespace host;
std::unique_ptr<GeometryObserver> GeometryObserver::open() {
  const auto* path = _wgetenv(L"WARVK_RT_GEOMETRY_FILE");
  if (!path || !*path) return {};
  return std::make_unique<GeometryObserver>(fs::path(path));
}
GeometryObserver::GeometryObserver(const fs::path& path) : locations([&] {
  if (!path.is_absolute() || fs::exists(path)) throw std::runtime_error("geometry output requires a fresh absolute path");
  fs::create_directories(path.parent_path());
  return fs::path(path).replace_extension(".locations.bin");
}()) {
  if (!path.is_absolute() || fs::exists(path)) throw std::runtime_error("geometry output requires a new absolute path");
  if (auto p = _wgetenv(L"WARVK_RT_BLOCKER"))
    witness=std::make_unique<BlockerWitness>(cinema::readJson(p)["triangle"]);
  if (auto p = _wgetenv(L"WARVK_RT_SUBJECTS")) {
    const auto config = cinema::readJson(p);
    for (const auto& item : config.as<cinema::Json::Array>()) {
      const double radius=item.number("radius",0), code=item.number("rawcode",0);
      if (subjects.size()>=32 || radius<=0 || code<0 || code>UINT32_MAX || code!=std::floor(code))
        throw std::runtime_error("invalid geometry subject");
      subjects.push_back({item["x"].as<double>(),item["y"].as<double>(),radius,uint32_t(code)});
    }
  }
  fs::create_directories(path.parent_path());
  out.open(path);
  out.exceptions(std::ios::failbit|std::ios::badbit);
  out << std::setprecision(9);
}
void GeometryObserver::Count::add(const Backend::DrawState& s,uint32_t elements) {
  ++draws;
  if (s.primitiveType==D3DPT_TRIANGLELIST || s.primitiveType==D3DPT_TRIANGLESTRIP ||
      s.primitiveType==D3DPT_TRIANGLEFAN) tris+=s.primitiveCount;
  vertices+=s.numVertices;
  vbBytes+=uint64_t(s.numVertices)*s.stride;
  if (s.indexBuffer) ibBytes+=uint64_t(elements)*2;
}
void GeometryObserver::Count::subtract(const Count& c) {
  draws-=c.draws; tris-=c.tris; vertices-=c.vertices; vbBytes-=c.vbBytes; ibBytes-=c.ibBytes;
}
void GeometryObserver::Count::write(std::ostream& out) const {
  out << '[' << draws << ',' << tris << ',' << vertices << ',' << vbBytes << ',' << ibBytes << ']';
}
void GeometryObserver::begin(uint64_t mapEpoch,uint64_t deviceEpoch) {
  abandon();
  const bool newEpoch=map!=mapEpoch || device!=deviceEpoch;
  if (newEpoch) slots={};
  active=collecting=true; ++sequence; map=mapEpoch; device=deviceEpoch;
  locations.begin(newEpoch);
  if (witness) witness->sent=witness->admitted=witness->unknown=0;
  materialStates={}; annotatedMaterial=materialDisagreements=batchDraws=0; dynamic={}; vbHistory={}; ibHistory={}; tagged={}; admitted={}; outcomes={};
  geometryRefs=bonesRefs=unknownPosition=nonTriangles=0;
  for (auto& s:subjects) s.originDraws=s.tagged=s.accepted=s.triangles=0;
}
void GeometryObserver::abandon() {
  if (active) {
    out << "{\"incomplete_scene\":" << sequence << ",\"frame\":" << sequence
        << ",\"location_draws\":" << locations.count() << ",\"map\":" << map << ",\"device\":" << device << "}\n";
    locations.finish(map,device,sequence);
  }
  active=collecting=false;
}
unsigned GeometryObserver::history(uint32_t id,uint64_t revision) {
  auto& latest=slots.at(id);
  // A later draw in the same frame retains the original classification.
  if (latest.revision!=revision || !latest.firstFrame)
    latest={revision,sequence,latest.firstFrame!=0};
  return latest.firstFrame==sequence ? unsigned(latest.changed) : 2;
}
void GeometryObserver::draw(const Backend::DrawState& s,uint32_t elements,bool mask,
    bool dv,bool di,uint64_t vr,uint64_t ir,const float* origin,bool first) {
  if (!collecting) return;
  if(first) batchDraws=0;
  unsigned state=unsigned(mask) | (unsigned(s.render.alphaBlendEnable!=0)<<1);
  replayMaterial.at(batchDraws++)=uint8_t(state);
  materialStates[state].add(s,elements);
  dynamic[unsigned(dv)+2*unsigned(di)].add(s,elements);
  vbHistory[history(s.vertexBuffer,vr)].add(s,elements);
  if (s.indexBuffer) ibHistory[history(s.indexBuffer,ir)].add(s,elements);
  if (!origin) ++unknownPosition;
  else for (auto& ref:subjects) {
    const double dx=origin[0]-ref.x,dy=origin[1]-ref.y;
    if (dx*dx+dy*dy<=ref.radius*ref.radius) ++ref.originDraws;
  }
  if (s.primitiveType<D3DPT_TRIANGLELIST || s.primitiveType>D3DPT_TRIANGLEFAN) ++nonTriangles;
}
void GeometryObserver::content(uint16_t schema) {
  if (!active) return;
  geometryRefs += schema==uint16_t(d9::AnnotationSchema::GeometryRef);
  bonesRefs += schema==uint16_t(d9::AnnotationSchema::BonesRef);
}
void GeometryObserver::caster(const scene::ShadowCaster& r,const Backend::DrawState& s,unsigned refusal,unsigned index,std::optional<bool> hasAlpha) {
  if (!collecting) return;
  const auto cls=scene::ClassifyCaster(r.category,r.stage,r.objectKind,(r.flags & scene::ShadowCasterFlag::UnitIdentityProven)!=0);
  // Caster records normally name triangle lists. Preserve the correct element
  // count even for a layout the admission boundary refused.
  const auto elements = uint32_t(d9::DrawElementCount(s.primitiveType,s.primitiveCount));
  tagged.at(size_t(cls)).add(s,elements);
  const unsigned outcome=refusal ? refusal : scene::IsWaterSurfaceRecord(r) ? 4 : 0;
  auto& bits=replayMaterial.at(index);
  if(hasAlpha.has_value() && !scene::IsWaterSurfaceRecord(r)){
    const unsigned front=unsigned(*hasAlpha) | (unsigned((r.flags & scene::ShadowCasterFlag::AlphaBlend)!=0)<<1);
    ++annotatedMaterial;
    if(bits!=front){
      Count c;c.add(s,elements);
      materialStates[bits].subtract(c); materialStates[front].add(s,elements);
      bits=uint8_t(front);++materialDisagreements;
    }
  }
  locations.tag(index,r,unsigned(cls),outcome,bits);
  outcomes.at(outcome).add(s,elements);
  if (!outcome) admitted.at(size_t(cls)).add(s,elements);
  for (auto& ref:subjects) {
    const double dx=r.world[12]-ref.x,dy=r.world[13]-ref.y;
    if (ref.rawcode ? r.rawcode==ref.rawcode : dx*dx+dy*dy<=ref.radius*ref.radius) {
      ++ref.tagged;
      if (!outcome) { ++ref.accepted; ref.triangles+=s.primitiveCount; }
    }
  }
}
static uint64_t cpuTime(HANDLE process) {
  FILETIME creation,exit,kernel,user;
  if (!process || !GetProcessTimes(process,&creation,&exit,&kernel,&user)) return 0;
  const auto ticks=[](FILETIME t){return (uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
  return ticks(kernel)+ticks(user);
}

void GeometryObserver::finish(uint64_t serial,uint64_t present,uint32_t width,uint32_t height,
    const scene::FramePacket& f,const scene::ShadowPacket& shadow,const host::dxvkcore::ShadowOutcome& result) {
  if (!active) return;
  active=collecting=false;
  locations.finish(map,device,sequence);
  out << "{\"version\":2,\"frame\":" << sequence << ",\"render_frame\":" << serial << ",\"present\":" << present << ",\"seq\":" << sequence
      << ",\"map\":" << map << ",\"device\":" << device << ",\"width\":" << width << ",\"height\":" << height;
  LARGE_INTEGER tick,freq;
  QueryPerformanceCounter(&tick); QueryPerformanceFrequency(&freq);
  const auto hostCpu=cpuTime(GetCurrentProcess()), frontCpu=cpuTime(peer);
  if (lastTick) {
    out << ",\"interval_ms\":" << 1000.0*(tick.QuadPart-lastTick)/freq.QuadPart
        << ",\"command_bytes\":" << commandBytes-lastBytes;
    if (lastHostCpu && hostCpu) out << ",\"host_process_cpu_ms\":" << .0001*(hostCpu-lastHostCpu);
    if (lastFrontCpu && frontCpu) out << ",\"x86_process_cpu_ms\":" << .0001*(frontCpu-lastFrontCpu);
  }
  lastTick=tick.QuadPart; lastBytes=commandBytes; lastHostCpu=hostCpu; lastFrontCpu=frontCpu;
  auto counts=[&](const char* name,const auto& group) {
    out << ",\"" << name << "\":[";
    for (size_t i=0;i<group.size();++i) { if (i) out << ','; group[i].write(out); }
    out << ']';
  };
  auto blend=materialStates[2];const auto& both=materialStates[3];
  blend.draws+=both.draws;blend.tris+=both.tris;blend.vertices+=both.vertices;
  blend.vbBytes+=both.vbBytes;blend.ibBytes+=both.ibBytes;
  counts("materials",std::array<Count,3>{materialStates[0],materialStates[1],blend});
  counts("material_states",materialStates);
  out<<",\"annotated_material_draws\":"<<annotatedMaterial<<",\"replay_material_disagreements\":"<<materialDisagreements;
  counts("dynamic",dynamic); counts("vb_history",vbHistory);
  counts("ib_history",ibHistory); counts("tagged",tagged); counts("admitted",admitted); counts("outcomes",outcomes);
  auto array=[&](const char* name,const auto& values) {
    out << ",\"" << name << "\":[";
    for (size_t i=0;i<values.size();++i) { if (i) out << ','; out << values[i]; }
    out << ']';
  };
  if (f.hasCamera) {
    array("view",f.camera.view); array("projection",f.camera.projection);
    out << ",\"game_frame\":" << f.camera.frame << ",\"game_time\":" << f.camera.gameTime;
    out << ",\"viewport\":[" << f.camera.x << ',' << f.camera.y << ',' << f.camera.width << ',' << f.camera.height << ']';
  }
  if (witness) out << ",\"witness\":[" << witness->sent << ',' << witness->admitted << ',' << witness->unknown << ']';
  if (shadow.hasLighting) array("sun",shadow.lighting.sunDirection);
  out << ",\"has_shadow_frame\":" << int(shadow.hasFrame) << ",\"omitted\":" << shadow.frame.omittedCasters
      << ",\"declared\":" << shadow.frame.casters << ",\"received\":" << result.received
      << ",\"refused\":" << result.refused << ",\"omission_reasons\":" << shadow.frame.omissionReasons
      << ",\"copied_bytes\":" << result.copiedBytes << ",\"geometry_refs\":" << geometryRefs
      << ",\"bones_refs\":" << bonesRefs << ",\"skinned\":" << shadow.frame.dynamicSkinnedOutputCount
      << ",\"poses\":" << shadow.frame.dynamicPoseCount << ",\"unknown_origin\":" << unknownPosition
      << ",\"non_triangles\":" << nonTriangles << ",\"subjects\":[";
  for (size_t i=0;i<subjects.size();++i) {
    const auto& s=subjects[i];
    if (i) out << ',';
    out << '[' << s.originDraws << ',' << s.tagged << ',' << s.accepted << ',' << s.triangles << ']';
  }
  out << "]}\n";
  if ((sequence & 63)==0) out.flush();
}
}
