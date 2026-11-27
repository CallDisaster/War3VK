#include "../tools/render_host/dxvk_core/nextgen/zodiacal_light.h"
int main() {
  using warvk::cinema::dustColumn;
  const double pole=dustColumn(0,1);
  if(!(pole>0) || pole!=dustColumn(-1,1) || pole!=dustColumn(1,1))return 1;
  const double ecliptic=dustColumn(0,0)/pole;
  if(!(ecliptic>1 && dustColumn(.8,0)/pole>ecliptic))return 2;
  for(int x=0;x<=40;x++)for(int y=0;y<=20;y++){
    const double value=dustColumn(x/20.-1.,y/20.)/pole;
    if(!std::isfinite(value) || value<=0)return 3;
  }
  return 0;
}
