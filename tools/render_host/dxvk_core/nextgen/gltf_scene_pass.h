#pragma once
#include "scene_assets.h"
#include "direct_lighting.h"
#include "sky_atmosphere_pass.h"
#include "../../../../src/d3d9/war3/effects/war3_shadow_scene.h"
namespace dxvk { struct War3FrameScene; namespace war3::effects {class ShadowCasterPool;} }
namespace warvk::rt { class FilmTimers; }
namespace warvk::cinema {
namespace scene=dxvk::war3::effects::scene;
class GltfScenePass {
public:
  std::unique_ptr<SceneExperiment> experiment;
  std::unique_ptr<DirectLighting> direct;
  bool cameraCull=false;
  void stage(std::vector<SceneAsset> scene){pending=std::move(scene);}
  void renderOpaque(CinemaGpu& gpu,const Look& look,const SkyAtmospherePass& sky,
      const scene::PointLights& lights,const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth,rt::FilmTimers* timers);
  void renderShadowCasters(War3FrameScene& scene,dxvk::war3::effects::ShadowCasterPool& pool,
      uint64_t frame,uint64_t map,uint64_t device,rt::FilmTimers* timers);
private:
  struct Batch {
    Rc<DxvkBuffer> vb,ib,instances;
    uint32_t vertices=0,indices=0;
    std::vector<Instance> placements,posed,visibleScratch;
    Rc<DxvkBuffer> visibleBuffer;
    uint32_t visibleCount=0;
    std::array<Rc<DxvkImageView>,5> textures;
    Material material;
    DrawBounds bounds;
    uint32_t rayMesh=0,directMesh=UINT32_MAX;
    Vector4 subsurface;
    bool castShadow=true, mirrored=false;
  };
  template<bool Measured> void recordOpaque(CinemaGpu& gpu,const Look& look,const SkyAtmospherePass& sky,
      const scene::PointLights& lights,const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth,rt::FilmTimers* timers);
  void upload(CinemaGpu& gpu);
  uint64_t lastShadowMap=0,lastShadowDevice=0;
  bool observedRefusal=false;
  std::optional<std::vector<SceneAsset>> pending;
  std::vector<Batch> batches;
};
}
