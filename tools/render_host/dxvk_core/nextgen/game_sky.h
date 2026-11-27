#pragma once
#include "volumetric_clouds_pass.h"
#include "../../../../src/d3d9/war3/effects/war3_game_sky.h"
#include "../../../../src/d3d9/war3/effects/war3_effect_scene.h"
#include "../../../../src/d3d9/war3/effects/war3_shadow_scene.h"

namespace warvk::cinema {
namespace game_scene=dxvk::war3::effects::scene;
bool setSkyCamera(FrameUniform&,const game_scene::Camera&,bool legacyMirror);

class GameSky {
  CinemaGpu gpu;
  SkyAtmospherePass sky;
  std::unique_ptr<VolumetricCloudsPass> clouds;
  Look look;
  Image meter;
  const std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
  // Display look: x EV offset in daylight, y/z glare core and veil as
  // fractions of the transmitted sun irradiance, w the horizontal illuminance
  // (lux) above which exposure adapts fully instead of the film's half.
  Vector4 tune{-.5f,.02f,.003f,1006.5f};
  Vector4 lutSun{0,0,0,-1.f}; // the sun the LUTs were built for; w<0 none yet
  float lutEyeZ=0.f;          // and the eye height
  // Cloud sea (warvk_game_sky.frag): x on, y relief, z albedo, w the vertical
  // depth (world units) over which terrain under a cloud bank's top fades into
  // the cloud, so the sea meets the slopes softly.
  Vector4 sea{0.f,1.1f,.85f,350.f};
  // The map's cloud bank (war3_game_sky.h cloudBank), last logged.
  dxvk::war3::gamesky::CloudBank bank;
  // Its billows: x noise per world unit (1/cell), y height below the top in
  // world units, z albedo. Dev override WARVK_GAME_SKY_BANK "cell,height,albedo".
  Vector4 bankLook{1.f/2800.f,380.f,.85f,0.f};
  // Their field, baked once a bank appears (warvk_game_sky_bank.comp), and the
  // shader revision it was baked with.
  Image bankField;
  uint64_t bankFieldVersion=UINT64_MAX;
  uint64_t frames=0, skipped=0, map=0;
  bool measured=false;
  struct Sample {
    std::array<Rc<DxvkQuery>,4> stamps;
    uint64_t frame=0;
  };
  std::array<Sample,8> samples{};
  uint64_t timestampMask=0;
  Sample* nextSample();
public:
  GameSky(const Rc<DxvkDevice>&,const Rc<DxvkContext>&,bool volumetricClouds,bool cloudSea);
  ~GameSky();
  static dxvk::war3::gamesky::Options forGame(void* gameProcess,uint32_t gamePid);
  void skippedDraw() { ++skipped; }
  // fog: the frame's fog volumes or null; volumetricLight: the frame has the
  // volumetric light, which then owns them.
  void draw(const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth,
            const game_scene::Camera&,const game_scene::Lighting&,
            const game_scene::FogVolumes* fog,bool volumetricLight,uint64_t epoch);
};
}
