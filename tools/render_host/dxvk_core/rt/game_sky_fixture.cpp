#include "../d3d9_backend.h"
#include "../nextgen/nextgen_json.h"
#include "../nextgen/wic_image_io.h"
#include "../../../../src/d3d9/war3/effects/war3_game_sky.h"
#include <cstdio>
#include <cmath>

namespace warvk::rt {
using namespace cinema;
using host::dxvkcore::D3D9Backend;
namespace scene=dxvk::war3::effects::scene;

int gameSkyFixture(int argc,wchar_t** argv) {
  try {
    if (argc!=4) throw std::runtime_error("--game-sky-fixture CAMERA.json OUTPUT.png");
    auto input=std::filesystem::absolute(argv[2]);
    auto j=readJson(input);
    auto options=dxvk::war3::gamesky::load(input.parent_path()/"settings.ini");
    uint32_t w=uint32_t(j.number("width",0)),h=uint32_t(j.number("height",0));
    if (w<128 || h<64 || w>1920 || h>1080) throw std::runtime_error("invalid fixture size");
    auto backend=std::make_unique<D3D9Backend>(options);
    backend->initialize(w,h);
    scene::FramePacket frame;
    scene::ShadowPacket shadow;
    frame.hasCamera=shadow.hasLighting=true;
    shadow.lighting.shadowsEnabled=0;
    auto read=[&](const char* key,auto& a) {
      const auto& v=j[key].as<Json::Array>();
      if (v.size()!=a.size()) throw std::runtime_error(key);
      for (size_t i=0;i<a.size();++i) a[i]=v[i].as<double>();
    };
    read("view",frame.camera.view); read("projection",frame.camera.projection);
    std::array<uint32_t,4> viewport;
    read("viewport",viewport);
    auto& c=frame.camera;
    c.x=viewport[0]; c.y=viewport[1]; c.width=viewport[2]; c.height=viewport[3];
    if (!c.width || !c.height || uint64_t(c.x)+c.width>w || uint64_t(c.y)+c.height>h)
      throw std::runtime_error("invalid viewport");
    read("sunDirection",shadow.lighting.sunDirection);
    read("sunColor",shadow.lighting.sunColor);
    shadow.lighting.sunIntensity=j.number("intensity",1);
    const bool tag=j.flag("nativeSky");
    D3D9Backend::DrawState s{};
    host::d9::FixedFunctionState fixed{};
    if (tag) {
      struct Vertex {float x,y,z,w; uint32_t color;};
      const Vertex tri[]={{0,0,.5f,1,0xffff00ff},{float(w),0,.5f,1,0xffff00ff},{0,float(h),.5f,1,0xffff00ff}};
      backend->createBuffer(1,sizeof(tri),false);
      backend->uploadBuffer(1,0,reinterpret_cast<const uint8_t*>(tri),sizeof(tri));
      const D3DVERTEXELEMENT9 decl[]={{0,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_POSITIONT,0},
                                      {0,16,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0}};
      backend->createDeclaration(1,decl,2);
      s.vertexBuffer=s.declaration=1;s.stride=sizeof(Vertex);s.numVertices=3;s.primitiveCount=1;
      s.viewport={0,0,w,h,0,1};s.render.zWriteEnable=FALSE;s.render.cullMode=D3DCULL_NONE;
      fixed.render[0]=FALSE;fixed.stages[0][0]=fixed.stages[0][4]=D3DTOP_SELECTARG1;
      fixed.stages[0][2]=fixed.stages[0][6]=D3DTA_DIFFUSE;
      s.gameSkybox=true;
    }
    const unsigned count=unsigned(j.number("frames",1));
    const double step=j.number("sunStepDeg",0)*.0174532925199433;
    const double elevation=std::atan2(-shadow.lighting.sunDirection[2],-shadow.lighting.sunDirection[0]);
    if (!count || count>120) throw std::runtime_error("invalid frame count");
    for (unsigned i=0;i<count;++i) {
      backend->clear(0xff000000,1.f);
      if (tag) backend->drawFixed(s,fixed);
      if (i==0 && tag) {
        auto pixels=backend->readback(h/4,1);
        const uint8_t* p=pixels.data()+4*(w/4);
        if ((p[0]==255 && p[1]==0 && p[2]==255)==options.enabled)
          throw std::runtime_error("native sky submission gate failed");
      }
      host::d9::ClearRegions rock;
      rock.flags=D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER;
      rock.color=0xff157bc2;rock.depth=std::nextafter(1.f,0.f);
      rock.count=1;rock.regions[0]={w/2,h/2,11,7};
      backend->clearRegions(rock);
      c.frame=i+1;
      if (step) shadow.lighting.sunDirection={float(-std::cos(elevation+i*step)),0,float(-std::sin(elevation+i*step)),0};
      backend->runBeforeUi(frame,shadow,i+1,1);backend->endShadowFrame();
    }
    std::vector<uint8_t> pixels;
    pixels.reserve(size_t(w)*h*4);
    for (uint32_t y=0;y<h;) {
      auto n=std::min(h-y,host::d9::ReadbackBandRows(w));
      auto band=backend->readback(y,n);pixels.insert(pixels.end(),band.begin(),band.end());y+=n;
    }
    auto p=&pixels[4*(size_t(h/2)*w+w/2)];
    if (p[0]!=0xc2 || p[1]!=0x7b || p[2]!=0x15) throw std::runtime_error("far geometry overwritten");
    writePng(argv[3],w,h,pixels.data());
    if (tag) {
      backend->destroy(D3D9Backend::ResourceType::Declaration,1);
      backend->destroy(D3D9Backend::ResourceType::VertexBuffer,1);
    }
    backend->finish();
    return 0;
  } catch (const std::exception& e) {std::fprintf(stderr,"game sky fixture: %s\n",e.what());return 1;}
}
}
