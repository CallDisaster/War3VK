#include "../tools/render_host/dxvk_core/nextgen/cinematic_director.h"
#include <cmath>
#include <stdexcept>
using namespace warvk::cinema;
int main(){
  auto read=[](const char* s){return decodeLook(parseJson(s),true);};
  auto defaults=read(R"({"atmosphere":{"model":"spectral"}})");
  if(defaults.exposureLaw.w!=1 || defaults.exposureLaw.y!=.5f || defaults.mist)return 1;
  auto fixed=read(R"({"atmosphere":{"model":"spectral","exposureEV100":9}})");
  if(fixed.exposureLaw.w!=0)return 2;
  Config cfg{};
  cfg.source=parseJson(R"({"atmosphere":{"model":"spectral"},"summitMist":{"enabled":true}})");
  cfg.timeline=parseJson(R"([{"t":0,"summitMist":{"densityScale":0,"volumes":[{"density":2}]}},{"t":2,"summitMist":{"densityScale":2,"volumes":[]}}])");
  auto mid=Timeline(cfg).evaluate(1);
  if(!mid.mist || mid.mist->medium.x!=1 || std::abs(mid.mist->volumes[0].centerSigma.w-.0006f)>1e-8f)return 3;
  if(Timeline(cfg).evaluate(2).mist->medium.x!=0)return 4;
  auto stock=read(R"({"summitMist":{"enabled":true,"volumes":[{"shape":"bad"}]}})");
  if(stock.mist || stock.spectral)return 5;
  try{read(R"({"atmosphere":{"model":"spectral"},"summitMist":{"enabled":true,"volumes":[{"halfSize":[1,0,2]}]}})");}
  catch(const std::runtime_error&){return 0;}
  return 6;
}
