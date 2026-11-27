#include "../src/d3d9/war3/effects/war3_game_sky.h"
#include "../src/d3d9/war3/effects/war3_shadow_scene.h"
#include "../tools/render_host/d3d9_annotation_wire.h"
#include <sstream>
#include <stdexcept>
namespace sky=dxvk::war3::gamesky;
namespace d9=warvk::host::d9;
int main() {
  for (auto row : {"","[Other]\nphysicalSky.enabled=1","[PlayerSettings]\nphysicalSky.enabled=oops"}) {
    std::istringstream in(row);
    if (sky::readOptions(in).enabled) throw std::runtime_error("unexpected opt-in");
  }
  std::istringstream ini("\xef\xbb\xbf[PlayerSettings]\r\nphysicalSky.enabled = true\r\nphysicalSky.clouds=1");
  auto opts=sky::readOptions(ini);
  if (!opts.enabled || !opts.clouds) throw std::runtime_error("lost settings");
  // clouds=1 is the cheap cloud sea; the volumetric pass needs its own key.
  if (opts.volumetric) throw std::runtime_error("clouds must not enable the volumetric pass");
  std::istringstream vol("[PlayerSettings]\nphysicalSky.enabled=1\nphysicalSky.volumetricClouds=1");
  auto v=sky::readOptions(vol);
  if (!v.volumetric || v.clouds) throw std::runtime_error("volumetric key");
  static_assert(sky::DrawTagSchema==uint16_t(d9::AnnotationSchema::DrawTag));
  auto bytes=d9::EncodeDrawTag({0,sky::SkyboxKind,0});
  if (!sky::matches(sky::DrawTagSchema,bytes.data(),bytes.size())) throw std::runtime_error("wire tag");
  for (auto wrong:{d9::DrawTag{1,sky::SkyboxKind,0},d9::DrawTag{0,0,0},d9::DrawTag{0,sky::SkyboxKind,1}}) {
    auto payload=d9::EncodeDrawTag(wrong);
    if (sky::matches(sky::DrawTagSchema,payload.data(),payload.size())) throw std::runtime_error("unrelated draw");
  }
  if (sky::matches(3,bytes.data(),bytes.size()) || sky::matches(1,bytes.data(),15))
    throw std::runtime_error("schema or byte count");
  // Cloud bank: the largest flat unrotated fog box, only without the volumetric light.
  namespace scene=dxvk::war3::effects::scene;
  scene::FogVolumes fog;
  auto box=[&](float x,float hx,float hy,float hz,float density) {
    auto& v=fog.volumes[fog.count++];
    v.shape=1; v.position={x,0.f,-650.f}; v.halfSize={hx,hy,hz}; v.density=density; v.edgeFeather=.5f;
    return &v;
  };
  box(0,1000,1000,500,.5f);                  // too small
  box(1,30000,30000,950,.35f);               // the bank
  box(2,40000,40000,45000,.5f);              // taller than wide
  box(3,50000,50000,900,.5f)->rotationDegrees={0,0,30}; // rotated
  box(4,60000,60000,900,0.f);                // no density
  auto b=sky::cloudBank(fog,false);
  if (!b.present || b.x!=1.f || b.top!=300.f || b.cover!=.35f || b.halfX!=30000.f || b.feather!=.5f)
    throw std::runtime_error("cloud bank choice");
  if (sky::cloudBank(fog,true).present) throw std::runtime_error("bank under the volumetric light");
  fog.volumes[1].active=0;
  if (sky::cloudBank(fog,false).present) throw std::runtime_error("inactive bank");
}
