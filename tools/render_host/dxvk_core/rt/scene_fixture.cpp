#include "../d3d9_backend.h"
#include "../nextgen/cinematic_director.h"
#include "../../../../src/d3d9/war3/effects/war3_effect_scene.h"
#include <psapi.h>
#include <cmath>
#include <fstream>
#include <iostream>

namespace warvk::rt {
// Runs inside the actual host executable so shader binaries, DXVK options,
// target formats, clear, passes, upload and PNG retirement cannot drift.
int sceneFixture(int argc,wchar_t** argv) {
  using namespace cinema;
  using host::dxvkcore::D3D9Backend;
  namespace scene = dxvk::war3::effects::scene;
  try {
    if (argc<6 || argc>8)
      throw std::runtime_error("--rt-film-fixture CONFIG EMPTY_OUTPUT WIDTH HEIGHT [lh|rh] [off]");
    const bool hasHand = argc>=7 && std::wstring_view(argv[6])!=L"off";
    const bool rh = hasHand && std::wstring_view(argv[6])==L"rh";
    const int next = hasHand ? 7 : 6;
    if ((hasHand && !rh && std::wstring_view(argv[6])!=L"lh") ||
        (argc>next && (argc!=next+1 || std::wstring_view(argv[next])!=L"off")))
      throw std::runtime_error("invalid fixture projection or timing mode");
    const bool timing=argc==next;
    const auto config = fs::absolute(argv[2]), output = fs::absolute(argv[3]);
    if (!fs::is_regular_file(config) || (fs::exists(output) && !fs::is_empty(output)))
      throw std::runtime_error("fixture requires a config and a fresh output directory");
    fs::create_directories(output);
    const auto width = std::stoul(argv[4]), height = std::stoul(argv[5]);
    if (!width || !height || width>3840 || height>2160)
      throw std::runtime_error("fixture extent/projection outside profile");
    _wputenv_s(L"WARVK_D3D9_STREAM",L"1");
    _wputenv_s(L"WARVK_CINEMATIC_CONFIG",config.c_str());
    _wputenv_s(L"WARVK_CINEMATIC_CAPTURE_DIR",output.c_str());
    _wputenv_s(L"WARVK_RT_FILM_TIMERS",timing?L"1":L"0");
    const auto cfg = loadConfig(config);
    // The long sequence is only for small no-game exposure measurements.
    // Keep the normal film, RT and full-resolution fixture limits in place.
    const bool longSequence=cfg.source.flag("fixtureLongExposureSeries") && width<=640 && height<=360
      && !cfg.rayDirect && std::wstring_view(argv[1])==L"--rt-film-fixture";
    if (!cfg.enabled || !cfg.capture.maxFrames || cfg.capture.maxFrames>(longSequence?480u:48u) || cfg.capture.warmup>16)
      throw std::runtime_error("fixture count outside the selected profile (48 frames, or 480 for a small exposure series)");
    std::optional<Timeline> sampleCamera;
    float jitterX=0,jitterY=0;
    if(cfg.source.has("fixtureJitterPx")){
      const auto& jitter=cfg.source["fixtureJitterPx"].as<Json::Array>();
      if(jitter.size()!=2 || cfg.look.camera.enabled)throw std::runtime_error("fixture jitter requires an input camera and two offsets");
      jitterX=float(jitter[0].as<double>());jitterY=float(jitter[1].as<double>());
      if(!std::isfinite(jitterX) || !std::isfinite(jitterY) || std::abs(jitterX)>1 || std::abs(jitterY)>1)
        throw std::runtime_error("fixture jitter exceeds one input pixel");
      sampleCamera.emplace(cfg);
    }
    auto backend=std::make_unique<D3D9Backend>();
    backend->initialize(width,height);
    if(cfg.rayDirect && cfg.look.skySamples>=1024)backend->fixtureDenseReference();
    const bool sceneTest=std::wstring_view(argv[1])==L"--rt-scene-test";
    const bool experiment=sceneTest || std::wstring_view(argv[1])==L"--rt-depth-fixture";
    if(experiment) backend->startSceneExperiment(output.c_str(),sceneTest);
    scene::FramePacket frame;
    scene::ShadowPacket shadow;
    shadow.hasFrame = shadow.hasLighting = true;
    frame.hasCamera = true;
    auto& cam = frame.camera;
    cam.width = width; cam.height = height; cam.maxZ = 1;
    for (unsigned i=0;i<4;++i) cam.view[5*i]=1;
    // The production director derives handedness and forward/reversed depth
    // from the incoming game projection before applying the timeline camera.
    cam.projection[0]=cam.projection[5]=1;
    cam.projection[10]=rh?-1.001f:1.001f; cam.projection[11]=rh?-1:1;
    cam.projection[14]=-1.001f;
    // Controlled later native draw through the stock fixed-function translator.
    // It spans both set and background and deliberately leaves depth untouched.
    const bool registration=std::wstring_view(argv[1])==L"--rt-registration-fixture";
    bool native=std::wstring_view(argv[1])==L"--rt-ownership-fixture";
    D3D9Backend::DrawState overlay{};host::d9::FixedFunctionState fixed{};
    if(native){
      struct V{float x,y,z,w;uint32_t color;};
      float w=float(width),v=float(height);
      V triangle[]={{w*.1f,v*.65f,.01f,1,0xff32d9d8},{w*.5f,v*.1f,.01f,1,0xff32d9d8},{w*.9f,v*.65f,.01f,1,0xff32d9d8}};
      backend->createBuffer(1,sizeof(triangle),false);
      backend->uploadBuffer(1,0,reinterpret_cast<const uint8_t*>(triangle),sizeof(triangle));
      D3DVERTEXELEMENT9 decl[]={{0,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_POSITIONT,0},
                                {0,16,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0}};
      backend->createDeclaration(1,decl,2);
      overlay.vertexBuffer=overlay.declaration=1;overlay.stride=sizeof(V);overlay.numVertices=3;overlay.primitiveCount=1;
      overlay.viewport={0,0,uint32_t(width),uint32_t(height),0,1};
      overlay.render.zWriteEnable=FALSE;
      fixed.render[0]=FALSE;fixed.stages[0][0]=fixed.stages[0][4]=D3DTOP_SELECTARG1;
      fixed.stages[0][2]=fixed.stages[0][6]=D3DTA_DIFFUSE;
    }
    const bool actorShadow=std::wstring_view(argv[1])==L"--rt-actor-shadow-fixture";
    if(actorShadow){
      // A posed figure supplied by the test as world-space triangles, like a
      // dynamic native stream. Never loaded by game capture or a film config.
      struct Vertex {float x,y,z;uint32_t diffuse;};
      std::ifstream mesh(config.parent_path()/"actor-triangles.bin",std::ios::binary|std::ios::ate);
      const auto bytes=mesh.tellg();
      if(bytes<=0 || bytes>1024*1024 || uint64_t(bytes)%(3*sizeof(Vertex)))
        throw std::runtime_error("invalid fixture actor triangle file");
      std::vector<Vertex> vertices(size_t(bytes)/sizeof(Vertex));
      mesh.seekg(0);mesh.read(reinterpret_cast<char*>(vertices.data()),bytes);
      if(!mesh)throw std::runtime_error("incomplete fixture actor triangle file");
      backend->createBuffer(1,uint32_t(bytes),false,true);
      backend->uploadBuffer(1,0,reinterpret_cast<const uint8_t*>(vertices.data()),uint32_t(bytes));
      D3DVERTEXELEMENT9 decl[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},
                               {0,12,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0}};
      backend->createDeclaration(1,decl,2);
      overlay.vertexBuffer=overlay.declaration=1;overlay.stride=sizeof(Vertex);
      overlay.numVertices=uint32_t(vertices.size());overlay.primitiveCount=overlay.numVertices/3;
      overlay.render.cullMode=D3DCULL_NONE;overlay.viewport={0,0,uint32_t(width),uint32_t(height),0,1};
      fixed.render[0]=FALSE;fixed.stages[0][0]=fixed.stages[0][4]=D3DTOP_SELECTARG1;
      fixed.stages[0][2]=fixed.stages[0][6]=D3DTA_DIFFUSE;
      for(unsigned i=0;i<4;i++)fixed.transforms[0].m[i][i]=1;
      std::memcpy(&fixed.transforms[1],cam.view.data(),64);
      std::memcpy(&fixed.transforms[2],cam.projection.data(),64);
    }
    const bool testWater=std::wstring_view(argv[1])==L"--rt-catalog-water-fixture";
    if(testWater){
      // A black lake bed and an ordinary fixed-function water draw. The
      // separate bed supplies raster depth through the later atmosphere pass.
      struct Vertex {float x,y,z;uint32_t color;float u,v;};
      Vertex quad[12]{};
      constexpr int corners[6][2]={{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}};
      for(int i=0;i<12;++i){
        auto xy=corners[i%6];bool water=i>=6;
        quad[i]={-3700.f+1400*xy[0],1050.f+915*xy[1],water?1900.f:1870.f,
                 water?0xa0ffffffu:0xff000000u,float(xy[0]),float(xy[1])};
      }
      backend->createBuffer(1,sizeof(quad),false);
      backend->uploadBuffer(1,0,reinterpret_cast<const uint8_t*>(quad),sizeof(quad));
      D3DVERTEXELEMENT9 decl[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},
             {0,12,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,16,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0}};
      backend->createDeclaration(1,decl,3);
      const uint32_t tex=0xb0603820;
      backend->createTexture(1,1,1);backend->uploadTexture(1,reinterpret_cast<const uint8_t*>(&tex),4);
      overlay.vertexBuffer=overlay.declaration=1;overlay.stride=sizeof(Vertex);
      overlay.numVertices=6;overlay.primitiveCount=2;overlay.render.cullMode=D3DCULL_NONE;
      overlay.viewport={0,0,uint32_t(width),uint32_t(height),0,1};
      overlay.render.zEnable=D3DZB_TRUE;overlay.render.zWriteEnable=1;overlay.render.zFunc=D3DCMP_LESSEQUAL;
      fixed.render[0]=FALSE;fixed.stages[0][0]=fixed.stages[0][4]=D3DTOP_SELECTARG1;
      fixed.stages[0][2]=fixed.stages[0][6]=D3DTA_DIFFUSE;
      for(unsigned i=0;i<4;++i)fixed.transforms[0].m[i][i]=1;
      std::memcpy(&fixed.transforms[1],cam.view.data(),64);std::memcpy(&fixed.transforms[2],cam.projection.data(),64);
    }
    if(registration){
      // Three symmetric squares follow the same fixed-function world-matrix route
      // as ordinary untranslated native vertex inputs. Their origins are surveyed.
      struct Vertex {float x,y,z; uint32_t color;};
      const Vertex vertices[]={{-6,-6,0,0xff30ecdb},{6,-6,0,0xff30ecdb},{6,6,0,0xff30ecdb},
                               {-6,-6,0,0xff30ecdb},{6,6,0,0xff30ecdb},{-6,6,0,0xff30ecdb}};
      backend->createBuffer(1,sizeof(vertices),false);
      backend->uploadBuffer(1,0,reinterpret_cast<const uint8_t*>(vertices),sizeof(vertices));
      D3DVERTEXELEMENT9 decl[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},
                               {0,12,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0}};
      backend->createDeclaration(1,decl,2);
      overlay.vertexBuffer=overlay.declaration=1;overlay.stride=sizeof(Vertex);
      overlay.numVertices=6;overlay.primitiveCount=2;overlay.render.cullMode=D3DCULL_NONE;
      if(registration){
        if(auto mode=_wgetenv(L"WARVK_FIXTURE_MARKER_CULL")){
          if(std::wstring_view(mode)==L"cw")overlay.render.cullMode=D3DCULL_CW;
          else if(std::wstring_view(mode)==L"ccw")overlay.render.cullMode=D3DCULL_CCW;
          else throw std::runtime_error("unknown marker cull mode");
        }
      }
      overlay.viewport={0,0,uint32_t(width),uint32_t(height),0,1};
      fixed.render[0]=FALSE;fixed.stages[0][0]=fixed.stages[0][4]=D3DTOP_SELECTARG1;
      fixed.stages[0][2]=fixed.stages[0][6]=D3DTA_DIFFUSE;
      for(unsigned i=0;i<4;i++)fixed.transforms[0].m[i][i]=1;
      std::memcpy(&fixed.transforms[1],cam.view.data(),64);
      std::memcpy(&fixed.transforms[2],cam.projection.data(),64);
    }
    std::ofstream stats(output/"fixture.jsonl");
    stats.exceptions(std::ios::failbit|std::ios::badbit);
    auto processCpuTicks=[] {
      FILETIME created{}, exited{}, kernel{}, user{};
      if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
        throw std::runtime_error("process CPU sample failed");
      auto ticks=[] (FILETIME t) { return (uint64_t(t.dwHighDateTime)<<32) | t.dwLowDateTime; };
      return ticks(kernel)+ticks(user);
    };
    for (uint32_t n=1; n<=cfg.capture.warmup+cfg.capture.maxFrames; ++n) {
      const uint64_t cpuStart=timing ? processCpuTicks() : 0;
      const auto start=Clock::now();
      if(sampleCamera){
        unsigned captured=n>cfg.capture.warmup ? n-cfg.capture.warmup-1 : 0;
        auto authored=sampleCamera->evaluate(cfg.capture.start+double(captured)/cfg.capture.fps).camera;
        cinematicCamera(cam,authored);
        cam.projection[8]+=cam.projection[11]*2*jitterX/width;
        cam.projection[9]-=cam.projection[11]*2*jitterY/height;
      }
      backend->clear(0xff000000,1.f);
      backend->beginWaterScene(shadow);
      if (!backend->cinematicEnabled()) throw std::runtime_error("cinema did not open");
      if(testWater){
        backend->fixtureBeforeNative(frame,shadow);
        backend->drawFixed(overlay,fixed);
        auto tile=overlay;tile.startIndex=6;tile.texture=1;tile.render.zWriteEnable=0;
        tile.render.alphaBlendEnable=1;tile.render.srcBlend=D3DBLEND_SRCALPHA;
        tile.render.destBlend=D3DBLEND_INVSRCALPHA;
        backend->drawFixedBatch(&tile,&fixed,1,nullptr,1);
        if(backend->stats().water.draws!=n)throw std::runtime_error("native water shader did not draw");
      }
      if(native){backend->fixtureBeforeNative(frame,shadow);backend->drawFixed(overlay,fixed);}
      if(actorShadow){
        backend->fixtureBeforeNative(frame,shadow);
        backend->drawFixed(overlay,fixed);
        shadow.frame.casters=cfg.source.flag("fixtureSubmitCaster",true)?1:0;
        if(shadow.frame.casters){
          scene::ShadowCaster record{};
          record.part=1;record.objectKind=1;record.objectHandle=0x100000;record.stage=10;
          record.flags=scene::ShadowCasterFlag::DepthTest|scene::ShadowCasterFlag::DepthWrite|
                       scene::ShadowCasterFlag::UnitIdentityProven;
          for(unsigned i=0;i<4;++i)record.world[5*i]=1.f;
          backend->addShadowCaster(overlay,record,nullptr,n,1,{},0);
        }
      }
      if(registration){
        backend->fixtureBeforeNative(frame,shadow);
        for(unsigned marker=0;marker<3;++marker){
          fixed.transforms[0].m[3][0]=-2194+(marker==2?400:0);
          fixed.transforms[0].m[3][1]=1152+(marker==1?400:0);
          fixed.transforms[0].m[3][2]=2002;
          backend->drawFixed(overlay,fixed);
        }
      }
      auto result=backend->runBeforeUi(frame,shadow,n,1);
      if(experiment) backend->finishSceneExperiment(n);
      backend->endShadowFrame();
      // A headless fixture has no Present to bound queued lit frames.
      if(cfg.rayDirect && n<=cfg.capture.warmup)backend->settleFixtureWarmup();
      const double wallMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
      const double cpuMs=timing ? double(processCpuTicks()-cpuStart)*0.0001 : 0;
      PROCESS_MEMORY_COUNTERS_EX memory{};
      memory.cb=sizeof(memory);
      if (!GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory)))
        throw std::runtime_error("process memory sample failed");
      stats << "{\"frame\":" << n << ",\"wall_ms\":" << wallMs << ",\"process_cpu_ms\":" << cpuMs << ",\"allocator_used_bytes\":" << result.deviceUsedBytes
            << ",\"allocator_reserved_bytes\":" << result.deviceAllocatedBytes
            << ",\"process_private_bytes\":" << memory.PrivateUsage
            << ",\"peak_working_set_bytes\":" << memory.PeakWorkingSetSize
            << ",\"map_executed\":" << result.shadow.mapExecuted
            << ",\"receiver_executed\":" << result.shadow.receiverExecuted << "}\n" << std::flush;
    }
    if(testWater)backend->destroy(D3D9Backend::ResourceType::Texture,1);
    if(native || registration || actorShadow || testWater){
      backend->destroy(D3D9Backend::ResourceType::Declaration,1);
      backend->destroy(D3D9Backend::ResourceType::VertexBuffer,1);
    }
    backend->finish();
    const auto manifest=readJson(output/"capture_manifest.json");
    if (!manifest.flag("complete") || manifest.list("frames").size()!=cfg.capture.maxFrames ||
        fs::is_regular_file(output/"rt_film_timing.jsonl")!=timing)
      throw std::runtime_error("fixture capture incomplete");
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "film fixture: " << e.what() << '\n';
    return 1;
  }
}
}
