#include <algorithm>
#include <cmath>
#include <cstdio>
using std::abs;
using std::log2;
using std::max;
using std::min;
#include "../subprojects/war3fx/shaders/warvk_catalog_meter.glsl"

int main() {
  constexpr float step=1.f/64.f;
  for(float slope : {0.f,.65f,.95f,1.f})
    for(float adaptation : {0.f,.5f,1.f})
      for(float width : {0.f,.12f,2.f})
        for(float extra : {0.f,.0025f,1.f}) {
          float previous=0;
          for(int i=0; i<=40*64; ++i) {
            const float lux=std::exp2(-20+i*step);
            const float day=12+adaptation*log2(max(lux,.000001f)/1006.5f);
            const float night=-3.7f+slope*log2((max(lux,.000001f)+extra)/(.000983f+extra));
            const float ev=photographicEV(lux,day,-3.7f,slope,.000983f,extra,width);
            if(!std::isfinite(ev) || (i && (ev-previous < -.00001f || ev-previous > step+.00001f))) {
              std::fprintf(stderr,"slope bound failed at %g lux\n",lux);
              return 1;
            }
            if(abs(night-day)>=width && ev!=min(night,day)) return 2;
            previous=ev;
          }
        }
  return 0;
}
