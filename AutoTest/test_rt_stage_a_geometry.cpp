#include "../tools/render_host/dxvk_core/rt/geometry_observer.h"
#include "../tools/render_host/dxvk_core/nextgen/wic_image_io.h"
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace warvk;
using namespace warvk::rt;
using cinema::Json;
namespace fs=std::filesystem;
static void check(bool ok,const char* reason) { if (!ok) throw std::runtime_error(reason); }

int main(int argc,char** argv) {
  try {
    _wputenv_s(L"WARVK_RT_GEOMETRY_FILE",L"");
    check(!GeometryObserver::open(),"OFF constructed observer");
    const auto folder=fs::temp_directory_path()/("warvk-rt-unit-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    check(fs::create_directory(folder),"test folder");
    struct Cleanup { fs::path p; ~Cleanup(){std::error_code ec;fs::remove_all(p,ec);} } cleanup{folder};
    // The timer wraps the file stream passed to the real WIC encoder. It must
    // preserve both encoded bytes and decoded pixels, and observe a real write.
    const std::vector<uint8_t> pixels={255,128,0,255, 0,128,255,255};
    cinema::PngTiming png;
    cinema::writePng(folder/"off.png",2,1,pixels.data());
    cinema::writePng(folder/"on.png",2,1,pixels.data(),&png);
    const auto plain=cinema::readBytes(folder/"off.png",65536);
    const auto timed=cinema::readBytes(folder/"on.png",65536);
    check(plain==timed && cinema::decodeImage(timed).bgra==pixels,"timers changed PNG");
    check(png.streamMs>0,"WIC file sink missed the write");
    const auto path=folder/"trace.jsonl";
    _wputenv_s(L"WARVK_RT_GEOMETRY_FILE",path.c_str());
    _wputenv_s(L"WARVK_RT_SUBJECTS",L""); _wputenv_s(L"WARVK_RT_BLOCKER",L"");
    auto obs=GeometryObserver::open();
    check(bool(obs),"ON failed to construct observer");
    Backend::DrawState d;
    d.vertexBuffer=2; d.indexBuffer=1; d.stride=12; d.numVertices=3; d.primitiveCount=1;
    scene::FramePacket f; scene::ShadowPacket shadow;
    host::dxvkcore::ShadowOutcome result;
    scene::ShadowCaster record; record.objectKind=1;
    for (unsigned i=1;i<=4;++i) {
      obs->begin(i==4?2:1,1);
      obs->draw(d,3,true,true,false,i>=3?12:10,9,nullptr);
      check(obs->inWorld(),"world enter did not enable collection");
      D3DVERTEXELEMENT9 pos{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0};
      float xyz[]={0,0,0,2,0,0,0,5,0}, transform[]={1,0,0,0,0,1,0,0,0,0,1,0,101,202,30,1};
      obs->locations.append(true,d,3,1,&pos,1,transform,false,reinterpret_cast<uint8_t*>(xyz),sizeof(xyz),nullptr);
      obs->caster(record,d,i==2?3:0,0);
      obs->endWorld();
      check(!obs->inWorld(),"world exit collected UI draws");
      obs->draw(d,3,true,true,false,110,19,nullptr);
      obs->finish(i,i,1920,1080,f,shadow,result);
    }
    obs.reset();
    std::ifstream location(folder/"trace.locations.bin",std::ios::binary);
    location.seekg(8+28+4);
    WorldLocations::Record spatial{};
    location.read(reinterpret_cast<char*>(&spatial),sizeof(spatial));
    check(bool(location) && spatial.flags==3 && spatial.origin[0]==101 && spatial.origin[2]==30,
          "missing fixed-function origin or world bounds");
    check(std::abs(spatial.box[0]-101)<.01 && std::abs(spatial.box[4]-207)<.01 && spatial.outcome==0,
          "wrong vertex fetch, world transform, or annotation ordinal");
    {
      const auto side=folder/"batch.bin";
      {
        WorldLocations batch(side); batch.begin(true);
        D3DVERTEXELEMENT9 pos{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0};
        d.vertexShader=1; batch.append(true,d,3,0,&pos,1,nullptr,false,nullptr,0,nullptr);
        batch.append(false,d,3,0,&pos,1,nullptr,false,nullptr,0,nullptr);
        scene::ShadowCaster annotated;
        annotated.rawcode=42;
        for (unsigned n=0;n<4;++n) annotated.world[n*5]=1;
        annotated.world[12]=-480; annotated.world[14]=64;
        batch.tag(1,annotated,0,2); batch.finish(1,1,1);
        d.vertexShader=0;
      }
      std::ifstream bytes(side,std::ios::binary); bytes.seekg(8+28+4);
      WorldLocations::Record first{},second{};
      bytes.read(reinterpret_cast<char*>(&first),sizeof(first));
      bytes.read(reinterpret_cast<char*>(&second),sizeof(second));
      check(bytes && first.flags==16 && !first.rawcode && second.flags==(16|4) &&
            second.origin[0]==-480 && second.origin[2]==64 && second.rawcode==42 && second.outcome==2,
            "programmable draw fabricated a position or caster annotation attached to wrong batch ordinal");
    }
    std::ifstream trace(path);
    for (unsigned i=1;i<=4;++i) {
      std::string line; std::getline(trace,line);
      auto row=cinema::parseJson(line);
      const unsigned bucket=i==2?2:i==3?1:0;
      auto cell=[&](const char* key,unsigned group,unsigned index) {
        return row.list(key).at(group).as<Json::Array>().at(index).as<double>();
      };
      check(cell("vb_history",bucket,0)==1,"changed VB incorrectly reused across revision/map");
      check(cell("materials",1,3)==36 && cell("materials",1,4)==6,"alpha/fetch byte census");
      check(cell("admitted",0,0)==(i!=2) && cell("outcomes",i==2?3:0,1)==1,"refusal counted as accepted");
    }
    // Reversed index order, nonzero offsets, negative base, and a translated world.
    BlockerWitness w(cinema::parseJson("[[10,0,0],[10,2,0],[10,0,5]]"));
    VertexMirror mirror;
    const float positions[]={99,99,99, 0,0,0, 0,2,0, 0,0,5};
    mirror.upload(2,sizeof(positions),0,reinterpret_cast<const uint8_t*>(positions),sizeof(positions));
    float world[]={1,0,0,0,0,1,0,0,0,0,1,0,10,0,0,1};
    D3DVERTEXELEMENT9 decl{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0};
    d.streamOffset=12; d.startIndex=1; d.baseVertexIndex=-1;
    std::vector<uint8_t> ib{99,0,3,0,1,0,2,0};
    auto match=[&] { return w.inspect(d,&decl,1,world,mirror.data(2,sizeof(positions)),sizeof(positions),&ib); };
    check(match()==BlockerWitness::Match::Equal,"valid indexed world triangle absent");
    d.primitiveCount=2;
    ib.insert(ib.begin()+2,{1,0,1,0,1,0});
    check(match()==BlockerWitness::Match::Equal,"batched second triangle absent");
    ib.erase(ib.begin()+2,ib.begin()+8); d.primitiveCount=1;
    ib[2]=2;
    check(match()==BlockerWitness::Match::Different,"duplicate corner admitted");
    ib[2]=3; world[12]=11;
    check(match()==BlockerWitness::Match::Different,"wrong world pose matched");
    world[12]=10; mirror.erase(2);
    check(match()==BlockerWitness::Match::Unknown,"destroyed static bytes reused");
    if (argc==3 && std::string(argv[1])=="--export") {
      fs::path dst=argv[2];
      check(fs::create_directory(dst),"CPU export requires a new directory");
      fs::copy_file(path,dst/"geometry.jsonl");
      fs::copy_file(folder/"trace.locations.bin",dst/"geometry.locations.bin");
    } else check(argc==1,"expected --export NEW_DIRECTORY");
    std::cout<<"observer OFF, revisions, map reset, refusal, fetch and world witness checks passed\n";
    return 0;
  } catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
  }
}
