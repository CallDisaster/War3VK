#include "../tools/render_host/dxvk_core/nextgen/cinematic_director.h"
#include "../tools/render_host/dxvk_core/nextgen/gltf_loader.h"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <cstring>

using namespace warvk::cinema;
namespace {
unsigned checks=0;
void check(bool ok,const char* name) {
  if(!ok)throw std::runtime_error(name);
  ++checks;
}
template<class F> void reject(F f,const char* name){bool error=false;try{f();}catch(const std::exception&){error=true;}check(error,name);}
void put(const fs::path& path,const std::string& contents){std::ofstream out(path,std::ios::binary);out<<contents;}
void append(std::vector<uint8_t>& dst,uint32_t n){auto p=reinterpret_cast<uint8_t*>(&n);dst.insert(dst.end(),p,p+4);}
void number(std::vector<uint8_t>& dst,float n){uint32_t v;std::memcpy(&v,&n,4);append(dst,v);}
std::vector<uint8_t> triangleGlb(){
  std::string json=R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":63}],"bufferViews":[{"buffer":0,"byteLength":60,"byteStride":20},{"buffer":0,"byteOffset":60,"byteLength":3}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":0,"byteOffset":12,"componentType":5126,"count":3,"type":"VEC2"},{"bufferView":1,"componentType":5121,"count":3,"type":"SCALAR"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"indices":2}]}],"nodes":[{"translation":[3,2,1],"children":[1]},{"mesh":0}],"scenes":[{"nodes":[0]}]})";
  while(json.size()%4)json+=' ';
  std::vector<uint8_t> b;for(float x:{0,0,0,0,0,1,0,0,1,0,0,1,0,0,1})number(b,x);
  b.insert(b.end(),{0,1,2,0});
  std::vector<uint8_t> glb;append(glb,0x46546c67);append(glb,2);append(glb,28+json.size()+b.size());
  append(glb,json.size());append(glb,0x4e4f534a);glb.insert(glb.end(),json.begin(),json.end());
  append(glb,b.size());append(glb,0x004e4942);glb.insert(glb.end(),b.begin(),b.end());return glb;
}
}
int main(){
  try{
    auto dir=fs::temp_directory_path()/("warvk-nextgen-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    check(fs::create_directory(dir),"private test directory");
    struct Cleanup {fs::path dir;~Cleanup(){std::error_code e;fs::remove_all(dir,e);}} cleanup{dir};
    auto json=parseJson(R"({"unicode":"\uD834\uDD1E","array":[true,false,null,-2.51e2]})");
    check(json.str("unicode")=="\xf0\x9d\x84\x9e","surrogate pair");check(json.list("array")[3].as<double>()==-251,"exponent");
    for(auto bad:{"1.e2","00","-","[1,]","{ \"x\":1,\"x\":2}","true false",R"("\udfff")",R"("\ud800x")","1e600",R"("\z")"})
      reject([&]{parseJson(bad);},"malformed JSON accepted");
    try{parseJson("{\n \"x\":!}");}catch(const std::exception& e){check(std::string(e.what()).find("2:6")!=std::string::npos,"line/column");}
    auto p=dir/"cinematic_config.json";put(p,"{}");check(!loadConfig(p).enabled,"absent enabled");
    put(p,R"({"enabled":true})");auto cfg=loadConfig(p);check(!cfg.capture.enabled && cfg.capture.fps==60 && !cfg.look.camera.enabled,"config defaults");
    ConfigWatch watch(cfg);
    auto validate=[](const Config& candidate){Timeline staged(candidate);};
    put(p,R"({"enabled":true,"timeline":"new-track.json"})");
    fs::last_write_time(p,fs::last_write_time(p)+std::chrono::seconds(2));
    check(!watch.poll(validate) && watch.revision==1 && watch.current.enabled,"retain last good revision");
    put(dir/"new-track.json",R"([{"t":0,"sun":{"timeOfDay":4}}])");Sleep(270);
    check(watch.poll(validate) && watch.revision==2 && Timeline(watch.current).evaluate(0).sunTime==4,"recover sidecar independently");
    cfg.timeline=parseJson(R"([{"t":2,"camera":{"eye":[4,0,0]}},{"t":0,"sun":{"azimuthDeg":350},"camera":{"eye":[0,0,0]}},{"t":1,"sun":{"azimuthDeg":10},"camera":{"eye":[1,0,0]}},{"t":3,"camera":{"eye":[9,0,0]}}])");
    Timeline timeline(cfg);auto mid=timeline.evaluate(.5);
    check(std::abs(mid.u.sun.y)<1e-5 && mid.u.sun.x>.99f,"shortest azimuth arc");
    check(std::abs(timeline.evaluate(1.5).camera.eye.x-2.25f)<1e-5,"Catmull-Rom");
    cfg.timeline=parseJson(R"([{"t":1},{"t":1}])");reject([&]{Timeline duplicate(cfg);},"duplicate timeline time");
    SceneCamera cam;cam.width=1280;cam.height=720;CameraSettings k;k.eye={4,-10,9,1};k.target={4,0,9,1};k.nearZ=1;k.farZ=100;
    for(float sign:{-1.f,1.f}) for(bool reversed:{false,true}) {
      cam.projection={};
      cam.projection[11]=sign;
      cam.projection[10]=sign*(reversed?-1.f:100.f)/99.f;
      cam.projection[14]=(reversed?100.f:-100.f)/99.f;
      cinematicCamera(cam,k);Matrix4 view,proj;
      std::memcpy(view.data,cam.view.data(),64);std::memcpy(proj.data,cam.projection.data(),64);
      auto vp=proj*view;auto nearPoint=vp*Vector4{4,-9,9,1},farPoint=vp*Vector4{4,90,9,1};
      check(std::abs(nearPoint.z/nearPoint.w-(reversed?1:0))<1e-5 &&
            std::abs(farPoint.z/farPoint.w-(reversed?0:1))<1e-5,"forward and reversed D3D depth");
      check(std::abs(nearPoint.x)+std::abs(nearPoint.y)<1e-5 && nearPoint.w>0,"camera forward");
    }
    auto glb=triangleGlb();auto model=loadGltf(glb,dir,true);
    check(model.primitives.size()==1 && model.parts.size()==1,"GLB primitive + node");
    auto& v=model.primitives[0].vertices[1];
    check(v.position[0]==1 && v.uv[0]==1 && v.normal[2]>.999f && v.tangent[0]>.999f && v.tangent[3]==1,"interleaved tangent frame");
    auto translation=model.parts[0].transform[3];check(std::abs(translation.y+1)<1e-5 && std::abs(translation.z-2)<1e-5,"Y-up node hierarchy");
    auto corrupt=glb;corrupt[corrupt.size()-2]=7;reject([&]{loadGltf(corrupt,dir,false);},"index bounds");
    glb.pop_back();reject([&]{loadGltf(glb,dir,false);},"chunk bounds");
    uint8_t pixels[]={0,20,100,255, 30,7,29,0, 80,70,60,200, 201,212,223,234};
    writePng(dir/"image.png",2,2,pixels);auto decoded=decodeImage(readBytes(dir/"image.png",100000));
    check(decoded.width==2 && decoded.height==2 && decoded.bgra.size()==16 && !std::memcmp(pixels,decoded.bgra.data(),16),"lossless WIC BGRA");
    auto proc=proceduralModel();check(proc.parts.size()==3 && proc.images[0].bgra[2]!=proc.images[0].bgra[18],"procedural normal texture");
    cfg.timeline=parseJson("[]");cfg.capture.enabled=true;cfg.capture.output=dir/"frames";cfg.capture.start=102;cfg.capture.fps=60;
    cfg.capture.warmup=1;cfg.capture.maxFrames=2;
    {
      CinematicDirector direct(cfg);direct.begin(cfg);
      check(!direct.wantsFrame(),"capture warmup");direct.begin(cfg);
      check(direct.wantsFrame(),"capture start");direct.writeFrame(pixels,2,2,41,16);
      check(std::abs(direct.begin(cfg).u.eyeTime.w-float(102+1./60))<1e-5 && direct.wantsFrame(),"fixed clock");
      direct.captureError(std::runtime_error("injected interrupted capture"));
    }
    auto manifest=readJson(cfg.capture.output/"capture_manifest.json");
    check(!manifest.flag("complete") && manifest.list("frames").size()==1,"interrupted capture stays incomplete");
    std::printf("warvk-nextgen-unit-test: %u checks passed\n",checks);
    return 0;
  }catch(const std::exception& e){std::fprintf(stderr,"FAIL after %u: %s\n",checks,e.what());return 1;}
}
