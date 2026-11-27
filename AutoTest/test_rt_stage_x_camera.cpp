#include "../tools/render_host/dxvk_core/nextgen/cinematic_director.h"

using namespace warvk::cinema;
int main() {
  const auto stock=decodeLook(parseJson("{}"));
  if(stock.catalog || stock.camera.legacyMirror)return 1;
  for(bool negativeZ : {false,true}) {
    for(bool legacy : {false,true}) {
      CameraSettings k{};
      k.eye={0,0,0,1};k.target={10,0,0,1};k.up={0,0,1,0};k.legacyMirror=legacy;
      SceneCamera cam{};cam.width=1920;cam.height=1080;
      cam.projection[11]=negativeZ?-1.f:1.f;
      cinematicCamera(cam,k);
      // Project north on the camera's horizontal axis, and zenith on vertical.
      if(cam.view[4]!=(legacy && !negativeZ?1.f:-1.f) || cam.view[9]!=1.f)return 2;
      if(cam.projection[11]!=(negativeZ?-1.f:1.f))return 3;
    }
  }
  Config c{};
  c.source=parseJson(R"({"atmosphere":{"model":"spectral"},"stars":{"model":"catalog","atlas":"local.atlas"}})");
  c.timeline=parseJson(R"([{"t":0,"stars":{"localSiderealTimeHours":23,"northAzimuthDeg":355}},{"t":2,"stars":{"localSiderealTimeHours":1,"northAzimuthDeg":5}}])");
  auto l=Timeline(c).evaluate(1);
  if(!l.catalog || l.u.night.z!=0 || l.catalog->sidereal!=24 || l.catalog->north!=360)return 4;
  if(l.catalog->photographic || l.catalog->contrast!=1 || l.catalog->intensity!=1)return 5;
  try { decodeLook(parseJson(R"({"stars":{"model":"catalog","atlas":"local.atlas"}})"));return 6; }
  catch(const std::runtime_error&) {}
  return 0;
}
