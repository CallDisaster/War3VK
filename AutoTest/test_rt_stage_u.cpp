#include "../tools/render_host/dxvk_core/nextgen/cinematic_director.h"

using namespace warvk::cinema;
int main() {
  auto stock=decodeLook(parseJson(R"({"clouds":{"enabled":true,"realScaleSea":true}})"));
  auto spectral=decodeLook(parseJson(R"({"atmosphere":{"model":"spectral"},"clouds":{"enabled":true}})"));
  if(stock.sea || spectral.sea || stock.u.aerial.w!=spectral.u.aerial.w)return 1;
  Config cfg{};
  cfg.source=parseJson(R"({"atmosphere":{"model":"spectral","worldToKmScale":0.000025},"clouds":{"enabled":true,"baseZ":-3940,"topZ":-1540,"realScaleSea":true}})");
  cfg.timeline=parseJson(R"([{"t":0,"clouds":{"billowSizeM":80}},{"t":2,"clouds":{"billowSizeM":160}}])");
  auto film=Timeline(cfg).evaluate(1);
  if(!film.sea || film.sea->shape.x!=120 || film.sea->shape.y!=46 || film.u.aerial.w!=1)return 2;
  if(film.u.cloudLayer.x!=-3940 || film.u.cloudLayer.y!=-1540)return 3;
  auto clear=decodeLook(parseJson(R"({"atmosphere":{"model":"spectral"},"clouds":{"enabled":false,"realScaleSea":true}})"));
  if(clear.sea || clear.u.aerial.w!=spectral.u.aerial.w)return 4;
  try{
    decodeLook(parseJson(R"({"atmosphere":{"model":"spectral"},"clouds":{"enabled":true,"realScaleSea":true,"seaExtinctionPerM":-1}})"));
  }catch(const std::runtime_error&){return 0;}
  return 5;
}
