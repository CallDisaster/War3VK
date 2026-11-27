#include "../tools/render_host/dxvk_core/rt/geometry_observer.h"
#include "../tools/render_host/dxvk_core/nextgen/nextgen_json.h"
#include <filesystem>
#include <fstream>
#include <iostream>

int main(int argc,char** argv) {
  const bool dropAlpha=argc==2 && std::string_view(argv[1])=="--drop-alpha";
  using namespace warvk;
  using namespace warvk::rt;
  namespace fs = std::filesystem;
  try {
    const auto dir=fs::temp_directory_path()/("warvk-material-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    if(!fs::create_directory(dir)) throw std::runtime_error("test directory exists");
    struct Cleanup { fs::path dir; ~Cleanup(){std::error_code ec;fs::remove_all(dir,ec);} } cleanup{dir};
    _wputenv_s(L"WARVK_RT_BLOCKER",L"");_wputenv_s(L"WARVK_RT_SUBJECTS",L"");
    auto path=dir/"trace.jsonl";
    {
      GeometryObserver obs(path);
      obs.begin(1,1);
      Backend::DrawState d;
      d.numVertices=3;d.primitiveCount=1;d.primitiveType=D3DPT_TRIANGLELIST;
      d.vertexBuffer=1;d.stride=12;
      for(unsigned i=0;i<4;++i){
        obs.draw(d,3,false,false,false,1,0,nullptr,i==0);
        obs.locations.append(i==0,d,3,0,nullptr,0,nullptr,false,nullptr,0,nullptr);
      }
      // All four replay states are opaque. Attach the actual draw-time bits
      // in reverse order to exercise the receive batch's ordinal.
      for(int i=3;i>=0;--i){
        scene::ShadowCaster caster;caster.objectKind=1;
        if(i&2)caster.flags|=scene::ShadowCasterFlag::AlphaBlend;
        obs.caster(caster,d,0,unsigned(i),!dropAlpha && bool(i&1));
      }
      obs.finish(1,1,1902,963,{}, {}, {});
    }
    std::ifstream in(path);std::string line;std::getline(in,line);auto row=cinema::parseJson(line);
    const auto& states=row.list("material_states");
    if(states.size()!=4 || row.number("annotated_material_draws",0)!=4 ||
       row.number("replay_material_disagreements",0)!=3) throw std::runtime_error("caster material reconciliation");
    for(auto& state:states) if(state.as<cinema::Json::Array>().at(0).as<double>()!=1)
      throw std::runtime_error("alpha-only or overlap count lost");
    std::ifstream side(dir/"trace.locations.bin",std::ios::binary);side.seekg(8+28+4);
    for(unsigned i=0;i<4;++i){
      WorldLocations::Record s{};
      if(!side.read(reinterpret_cast<char*>(&s),sizeof(s)) || s.material!=std::min(i,2u))
        throw std::runtime_error("material attached to wrong spatial row");
    }
    return 0;
  } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
