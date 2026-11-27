#pragma once
#include "gltf_loader.h"

namespace warvk::cinema {
struct Instance {Matrix4 model; Vector4 tintAndWind;};
static_assert(sizeof(Instance)==80);
struct SceneAsset {
  Model model; std::vector<Instance> placements;
  bool castShadow=true, directSurface=true;
  float normalStrength=1,subsurfaceStrength=0;
  Vector4 subsurfaceColor{1,.5f,.2f,0};
};
std::vector<SceneAsset> loadScene(const Config& config);
std::vector<bool> cutoutImages(const Model& model);
uint32_t textureLevels(uint32_t width, uint32_t height, bool mips);
}
