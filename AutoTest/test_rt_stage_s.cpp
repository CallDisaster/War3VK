#include "../tools/render_host/dxvk_core/nextgen/cinematic_director.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace warvk::cinema;
static void expect(bool x,const char* msg){if(!x)throw std::runtime_error(msg);}
int main(){
  try{
    auto stock=decodeLook(parseJson(R"({"sun":{"warmthTint":[0.2,0.5,0.8],"intensity":3}})"),true);
    expect(!stock.spectral && stock.u.sunTint.x==.2f && stock.u.sunTint.w==3,"stock sun handling changed");
    Config c;c.rayDirect=true;
    c.source=parseJson(R"({"atmosphere":{"model":"spectral","exposureEV100":8},"sun":{"warmthTint":[1,0,0],"intensity":5},"lighting":{"keyTint":[1,2,3]}})");
    c.timeline=parseJson(R"([{"t":0,"atmosphere":{"ozoneDU":200,"spectralSamples":21}},{"t":2,"atmosphere":{"ozoneDU":400,"spectralSamples":41}}])");
    auto l=Timeline(c).evaluate(1);
    expect(l.spectral && l.spectral->air.x==300 && l.spectral->layer.z==.8f,"timeline column or ground reflectance lost");
    expect(Timeline(c).evaluate(2).spectral->layer.w==41,"spectral quadrature key did not switch");
    expect(l.u.sunTint.x==1 && l.u.sunTint.y==1 && l.u.sunTint.z==1 && l.keyTint.z==3,"implicit solar tint or lost explicit gel");
    expect(std::abs(l.spectral->camera.x*1.2f*256-1)<1e-6 && l.spectral->layer.w==21,"unit scale or quadrature changed");
    bool invalid=false;
    try{decodeLook(parseJson(R"({"atmosphere":{"model":"spectral","spectralSamples":22}})"));}
    catch(const std::runtime_error&){invalid=true;}
    expect(invalid,"unsupported spectral quadrature accepted");
    std::cout<<"stock, timeline, photometry, gels and spectral count passed\n";
    return 0;
  }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
