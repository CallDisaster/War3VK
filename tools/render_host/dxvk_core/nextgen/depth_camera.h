#pragma once
#include "nextgen_config.h"
#include "../rt/core/indexed_scene.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace warvk::cinema {
// Factor the *rasterized* projective transform around its optical center.
// Evaluating z relative to the far plane avoids cancellation in homogeneous W.
inline rt::core::SunFrame depthCamera(const FrameUniform& u,uint32_t w,uint32_t h) {
  double a[4][8]{};
  for(int r=0;r<4;++r)for(int c=0;c<4;++c){a[r][c]=u.viewProj[c][r];a[r][4+c]=r==c;}
  for(int k=0;k<4;++k){
    int pivot=k;
    for(int j=k+1;j<4;++j) if(std::abs(a[j][k])>std::abs(a[pivot][k]))pivot=j;
    if(std::abs(a[pivot][k])<1e-15)throw std::runtime_error("singular raster projection");
    if(pivot!=k)for(int c=0;c<8;++c)std::swap(a[k][c],a[pivot][c]);
    double div=a[k][k];for(auto& x:a[k])x/=div;
    for(int r=0;r<4;++r)if(r!=k){double scale=a[r][k];for(int c=0;c<8;++c)a[r][c]-=scale*a[k][c];}
  }
  rt::core::SunFrame f{};
  for(int r=0;r<3;++r)f.eye[r]=float(a[r][6]/a[3][6]);
  for(int r=0;r<4;++r)for(int c=0;c<4;++c) {
    double v=a[r][c+4],hom=a[3][c+4];
    if(c==3 && u.depthRange.w>0){v+=a[r][6];hom+=a[3][6];}
    f.inverse[4*c+r]=float(r==3?v:v-double(f.eye[r])*hom);
  }
  std::memcpy(f.sun.data(),&u.sun,16);std::memcpy(f.depthRange.data(),&u.depthRange,16);
  f.width=w;f.height=h;return f;
}
}
