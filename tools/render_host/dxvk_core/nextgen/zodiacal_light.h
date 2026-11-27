#pragma once
#include <cmath>

namespace warvk::cinema {
// Optically thin sunlight scattered by a flattened heliocentric dust cloud.
// Earth is at (1,0,0) AU. The density exponent follows the DIRBE smooth-cloud
// fit. The vertical profile and single HG phase are approximations for V band.
inline double dustColumn(double cosLongitude,double sinLatitude) {
  const double towardSun=cosLongitude*std::sqrt(1.-sinLatitude*sinLatitude);
  double integral=0.;
  constexpr int samples=96;
  for(int i=0;i<samples;i++){
    const double u=(i+.5)/samples, t=6*u*u;
    const double r=std::sqrt(1.+t*t-2*t*towardSun);
    if(r<.15 || r>5.2)continue;
    const double phase=std::pow(1.+.25*.25-2*.25*(towardSun-t)/r,-1.5);
    const double density=std::pow(r,-1.34)*std::exp(-t*sinLatitude/(.18*r));
    integral+=density*phase/(r*r)*(12*u/samples);
  }
  return integral;
}
}
