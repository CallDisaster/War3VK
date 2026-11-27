#include "cinematic_director.h"
#include "wic_image_io.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace warvk::cinema {
Timeline::Timeline(const Config& c):base(c.source),direct(c.rayDirect) {
  auto keys=c.timeline.as<Json::Array>();
  for(auto& k:keys) {k.as<Json::Object>(); if(!k.has("t"))throw std::runtime_error("timeline key missing t");k["t"].as<double>();}
  std::stable_sort(keys.begin(),keys.end(),[](auto& a,auto& b){return a.number("t",0)<b.number("t",0);});
  double previous=-std::numeric_limits<double>::infinity();
  for(auto& key:keys){
    auto t=key.number("t",0);if(t==previous)throw std::runtime_error("duplicate timeline time");previous=t;
    // Validate complete key poses during staging. Sparse fields have independent tracks.
    Json sample=base;
    for(auto& [group,fields]:key.as<Json::Object>())if(group!="t"){
      if(!sample.has(group)) std::get<Json::Object>(sample.value)[group]={Json::Object{}};
      auto& dst=std::get<Json::Object>(std::get<Json::Object>(sample.value).at(group).value);
      for(auto& [name,value]:fields.as<Json::Object>()){
        auto& track=tracks[{group,name}];
        if(!track.empty() && track.front().value.value.index()!=value.value.index())throw std::runtime_error("timeline field type changed");
        track.push_back({t,value});dst[name]=value;
      }
    }
    decodeLook(sample,direct);
  }
}
Look Timeline::evaluate(double t) const {
  Json resolved=base;
  for(auto& [field,track]:tracks) {
    auto next=std::upper_bound(track.begin(),track.end(),t,[](double x,auto& k){return x<k.time;});
    size_t i=next==track.begin()?0:size_t(next-track.begin()-1),j=std::min(i+1,track.size()-1);
    auto& a=track[i];auto& b=track[j];Json value=a.value;
    const bool discrete=(field.first=="atmosphere" && field.second=="spectralSamples")
                     || (field.first=="summitMist" && field.second=="volumes");
    if(t>a.time && j!=i && !discrete){
      double u=std::clamp((t-a.time)/(b.time-a.time),0.,1.);
      if(auto x=std::get_if<double>(&value.value)){
        double delta=b.value.as<double>()-*x;
        if(field.second=="azimuthDeg" || field.second=="rollDeg" || field.second=="northAzimuthDeg")delta=std::remainder(delta,360.);
        if(field.first=="stars" && field.second=="localSiderealTimeHours")delta=std::remainder(delta,24.);
        *x+=delta*u*u*(3-2*u);
      } else if(auto out=std::get_if<Json::Array>(&value.value)){
        const auto& p=track[i?i-1:i];const auto& q=track[std::min(j+1,track.size()-1)];
        for(size_t k=0;k<out->size();k++){
          auto get=[&](const Key& key){return key.value.as<Json::Array>().at(k).as<double>();};
          double x=get(a),y=get(b),dt=b.time-a.time;
          double m=(y-get(p))*dt/(b.time-p.time), n=(get(q)-x)*dt/(q.time-a.time);
          (*out)[k].value=x+u*(m+u*(3*(y-x)-2*m-n+u*(2*(x-y)+m+n)));
        }
      }
    }
    auto& group=std::get<Json::Object>(resolved.value)[field.first];
    if(std::holds_alternative<std::nullptr_t>(group.value))group.value=Json::Object{};
    std::get<Json::Object>(group.value)[field.second]=std::move(value);
  }
  return decodeLook(resolved,direct);
}
void cinematicCamera(SceneCamera& c,const CameraSettings& k) {
  if(!c.width || !c.height) throw std::runtime_error("camera has no viewport");
  // Preserve the signed visible view-Z of the incoming D3D perspective projection.
  const auto& source=c.projection;
  const bool rh=source[11]<=0;
  // Solve the incoming D3D rational depth transform at two interior samples.
  // This works for finite and infinite far planes and avoids endpoint singularities.
  auto viewDepth=[&](float ndc){return std::abs((source[14]-ndc*source[15])/(ndc*source[11]-source[10]));};
  const float front=viewDepth(.25f),back=viewDepth(.75f);
  const bool reversed=std::isfinite(front) && std::isfinite(back) && front>back;
  auto cross=[](Vector4 a,Vector4 b){return Vector4{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x,0};};
  auto dot=[](Vector4 a,Vector4 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
  auto z=k.target-k.eye;z.w=0;
  if(dxvk::length(z)<.001f)throw std::runtime_error("camera eye equals target");
  z=dxvk::normalize(z)*(rh?-1.f:1.f);
  auto x=cross(k.up,z);
  if(dxvk::length(x)<.0001f)x=cross(std::abs(z.z)<.9f?Vector4{0,0,1,0}:Vector4{0,1,0,0},z);
  x=dxvk::normalize(x);auto y=cross(z,x);
  // A positive D3D view Z can still describe a right-handed geographic world.
  if (!rh && !k.legacyMirror) x=-x;
  float roll=k.roll*.01745329252f;
  auto right=x*std::cos(roll)+y*std::sin(roll),up=y*std::cos(roll)-x*std::sin(roll);
  Matrix4 v({right.x,up.x,z.x,0},{right.y,up.y,z.y,0},{right.z,up.z,z.z,0},
            {-dot(right,k.eye),-dot(up,k.eye),-dot(z,k.eye),1});
  float fy=1.f/std::tan(.00872664626f*k.fov),sign=rh?-1.f:1.f;
  Matrix4 proj(0.f);proj[0].x=fy*float(c.height)/c.width;proj[1].y=fy;
  const float span=k.farZ-k.nearZ;
  proj[2].z=sign*(reversed?-k.nearZ:k.farZ)/span;
  proj[2].w=sign;
  proj[3].z=(reversed?1.f:-1.f)*k.nearZ*k.farZ/span;
  std::memcpy(c.view.data(),v.data,64);std::memcpy(c.projection.data(),proj.data,64);
}
CinematicDirector::CinematicDirector(const Config& c):timeline(c),capture(c.capture),origin(Clock::now()) {
  if(c.capture.actorClock){
    actor=std::make_unique<FilmActorCapture>(capture.start,capture.fps,capture.actorWriteMs,capture.actorWaitMs);
    if(!capture.maxFrames)throw std::runtime_error("film actor capture requires maxFrames");
    fs::create_directories(capture.output);
    if(fs::exists(capture.output/"capture_manifest.json"))throw std::runtime_error("film actor output already used");
    ownsDirectory=true;manifest(false);
  }
}
void CinematicDirector::configure(const Config& c,Timeline next) {
  if(actor || c.capture.actorClock)throw std::runtime_error("film actor chunk configuration is immutable");
  auto& n=c.capture;
  if(n.enabled!=capture.enabled || n.output!=capture.output || n.start!=capture.start || n.fps!=capture.fps ||
     n.end!=capture.end || n.maxFrames!=capture.maxFrames || n.warmup!=capture.warmup){
    if(ownsDirectory)manifest(done && !failed);
    frames.clear();warmed=0;done=false;failed=false;ownsDirectory=false;
  }
  capture=n;
  timeline=std::move(next);
}
Look CinematicDirector::begin(const Config& c) {
  time=capture.enabled?capture.start+double(frames.size())/capture.fps:
       c.scrub>=0?c.scrub:std::chrono::duration<double>(Clock::now()-origin).count();
  auto look=timeline.evaluate(time);look.u.eyeTime.w=float(time);return look;
}
bool CinematicDirector::wantsFrame(uint32_t camera,uint32_t present){
  if(!capture.enabled || done)return false;
  if(warmed<capture.warmup){++warmed;return false;}
  if(actor){try{return actor->match(camera,present);}catch(const std::exception& e){captureError(e);return false;}}
  return true;
}
namespace {
void writeSpriteMatrix(std::ostream& out,const film_actor::Actor& actor){
  if(!actor.matrixValid)return;
  out<<",\"spriteUniformScale\":"<<actor.uniformScale<<",\"spriteMatrix3x4\":[";
  for(unsigned i=0;i<12;++i){if(i)out<<',';out<<actor.spriteMatrix[i];}
  out<<']';
}
std::wstring frameName(size_t number){
  std::wostringstream os;os<<L"frame_"<<std::setfill(L'0')<<std::setw(6)<<number<<L".png";return os.str();
}
}
void CinematicDirector::writeFrame(const uint8_t* bgra,uint32_t w,uint32_t h,uint64_t serial,uint64_t finiteComponents,PngTiming* png){
  fs::create_directories(capture.output);
  if(!ownsDirectory && fs::exists(capture.output/"capture_manifest.json"))throw std::runtime_error("capture directory already has a manifest");
  auto name=capture.output/frameName(frames.size()+1),temp=name;temp+=L".pending";
  if(fs::exists(name) || fs::exists(temp))throw std::runtime_error("capture filename already in use");
  if (png) {
    const auto start = Clock::now();
    writePng(temp,w,h,bgra,png);
    png->totalMs = std::chrono::duration<double,std::milli>(Clock::now()-start).count();
  } else writePng(temp,w,h,bgra);
  if(actor){
    try{actor->checkPublication();}catch(...){fs::remove(temp);throw;}
  }
  fs::rename(temp,name);
  ownsDirectory=true;frames.push_back({serial,time,w,h,finiteComponents});
  done=(capture.maxFrames && frames.size()>=capture.maxFrames) || (capture.end && capture.start+frames.size()/capture.fps>capture.end+1e-10);
  if(actor){
    actorFrames.push_back({actor->matched,actor->draws(),actor->casters()});
    try{
      actor->commit(done,[&]{ manifest(done); });
    }catch(...){
      actorFrames.pop_back();frames.pop_back();done=false;
      std::error_code ignored;fs::remove(name,ignored);
      throw;
    }
  }else manifest(done);
  std::fprintf(stderr,"Cinema BeforeUi PNG %ls frame=%llu t=%.9f\n",name.c_str(),(unsigned long long)serial,time);
}
void CinematicDirector::manifest(bool complete){
  if(!ownsDirectory)return;
  auto path=capture.output/"capture_manifest.json",tmp=path;tmp+=L".pending";
  std::ofstream out(tmp,std::ios::trunc);out.exceptions(std::ios::failbit|std::ios::badbit);
  out<<std::setprecision(17)<<"{\"schema\":\"warvk-cinema-capture/v1\",\"beforeUi\":true,\"complete\":"<<(complete?"true":"false")
     <<",\"fps\":"<<capture.fps<<",\"startTime\":"<<capture.start<<",\"warmupFrames\":"<<warmed<<",\"frames\":[";
  for(size_t i=0;i<frames.size();i++){auto& f=frames[i];if(i)out<<',';out<<"{\"file\":\""<<fs::path(frameName(i+1)).string()
     <<"\",\"sourceFrame\":"<<f.serial<<",\"t\":"<<f.time<<",\"width\":"<<f.width<<",\"height\":"<<f.height<<",\"finiteComponents\":"<<f.finiteComponents;
    if(actor){const auto& row=actorFrames.at(i);const auto& p=row.packet;const auto& a=p.actor;
      out<<",\"absoluteFrame\":"<<p.target.frame<<",\"targetMs\":"<<p.target.timeMs
         <<",\"sequence\":"<<a.sequence<<",\"phaseMs\":"<<a.phaseMs<<",\"gameFrame\":"<<a.observedFrame
         <<",\"clipStartMs\":"<<a.clipStart<<",\"clipEndMs\":"<<a.clipEnd<<",\"evaluatedStampMs\":"<<a.evaluatedStamp
         <<",\"poseAppliedGameFrame\":"<<a.appliedFrame<<",\"actorHandle\":"<<a.handle<<",\"actorEpoch\":"<<a.epoch
         <<",\"actorDraws\":"<<row.draws<<",\"acceptedActorCasters\":"<<row.casters
         <<",\"spriteWorld\":["<<a.world[0]<<','<<a.world[1]<<','<<a.world[2]<<']'
         <<",\"mapWorld\":["<<a.mapWorld[0]<<','<<a.mapWorld[1]<<','<<a.mapWorld[2]<<']';
      writeSpriteMatrix(out,a);
    }
    out<<'}';}
  out<<']';
  if(actor){
    const auto& watch=actor->observed.actor;
    out<<",\"actorClock\":true,\"failure\":"<<std::quoted(failure)
       <<",\"lastObserved\":{\"handle\":"<<watch.handle<<",\"mapEpoch\":"<<watch.epoch
       <<",\"gameFrame\":"<<watch.observedFrame<<",\"evaluatedStampMs\":"<<watch.evaluatedStamp
       <<",\"clipStartMs\":"<<watch.clipStart<<",\"clipEndMs\":"<<watch.clipEnd
       <<",\"cameraFrame\":"<<actor->lastCamera<<",\"presentFrame\":"<<actor->lastPresent
       <<",\"annotatedDraws\":"<<actor->draws()
       <<",\"spriteWorld\":["<<watch.world[0]<<','<<watch.world[1]<<','<<watch.world[2]<<']'
       <<",\"mapWorld\":["<<watch.mapWorld[0]<<','<<watch.mapWorld[1]<<','<<watch.mapWorld[2]<<']';
    writeSpriteMatrix(out,watch);out<<'}';
  }
  out<<"}\n";out.close();
  if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("capture manifest rename");
}
void CinematicDirector::captureError(const std::exception& e){std::fprintf(stderr,"Cinema capture stopped: %s\n",e.what());done=true;failed=true;
  if(actor){actor->stop();failure=e.what();for(auto& c:failure)if(static_cast<unsigned char>(c)<32)c=' ';
    try{manifest(false);}catch(const std::exception& reason){std::fprintf(stderr,"Film actor receipt: %s\n",reason.what());}}
}
CinematicDirector::~CinematicDirector(){if(actor)actor->stop();try {manifest(done && !failed);}catch(const std::exception& e){std::fprintf(stderr,"Cinema manifest: %s\n",e.what());}}
}
