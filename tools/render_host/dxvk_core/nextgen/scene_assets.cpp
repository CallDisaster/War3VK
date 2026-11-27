#include "scene_assets.h"
#include <algorithm>

namespace warvk::cinema {
std::vector<SceneAsset> loadScene(const Config& config) {
  std::vector<SceneAsset> out;std::map<std::string,size_t> names;
  const auto& scene=config.scene;
  for(auto& j:scene.list("assets")){
    auto id=j.str("id",j.str("name"));auto axis=j.str("upAxis","Y");
    if(id.empty() || !names.emplace(id,out.size()).second || (axis!="Y" && axis!="Z")) throw std::runtime_error("invalid scene asset id/upAxis");
    auto path=config.scenePath.parent_path()/fs::u8path(j.str("path"));SceneAsset a;
    a.model=loadGltf(readBytes(path,256u<<20),path.parent_path(),axis=="Y");a.castShadow=j.flag("castShadow",true);
    if(config.rayDirect)a.directSurface=j.flag("rtSurface",true);
    a.normalStrength=scalar(j,"normalStrength",1,0,10);a.subsurfaceStrength=scalar(j,"subsurfaceStrength",0,0,10);
    a.subsurfaceColor=vector(j,"subsurfaceColor",a.subsurfaceColor);a.subsurfaceColor.w=scalar(j,"windSway",0,0,100);
    out.push_back(std::move(a));
  }
  for(auto& j:scene.list("instances")){
    auto& a=out.at(names.at(j.str("asset")));
    auto model=instanceTransform(vector(j,"pos",{}),vector(j,"rotDeg",{}),vector(j,"scale",{1,1,1,0}));
    if(std::abs(determinant(model))<1e-10f) throw std::runtime_error("singular instance");
    auto tint=vector(j,"tint",{1,1,1,a.subsurfaceColor.w});
    a.placements.push_back({model,tint});
  }
  if(scene.flag("proceduralTestScene")){
    SceneAsset a; a.model=proceduralModel();a.subsurfaceStrength=.8f;
    a.normalStrength=scalar(scene,"proceduralNormalStrength",1,0,10);
    a.placements.push_back({instanceTransform(vector(scene,"proceduralOrigin",{}),{},vector(scene,"proceduralScale",{1,1,1,0})),{1,1,1,0}});
    out.push_back(std::move(a));
  }
  return out;
}
std::vector<bool> cutoutImages(const Model& model) {
  std::vector<bool> cutout(model.images.size());
  for (const auto& prim : model.primitives)
    if (prim.material.alpha != Material::Opaque && prim.material.textures[0] >= 0)
      cutout.at(prim.material.textures[0]) = true;
  return cutout;
}

uint32_t textureLevels(uint32_t width, uint32_t height, bool mips) {
  uint32_t side = std::max(width, height), levels = 1;
  if (mips && side >= 8)
    while (side > 1) { side >>= 1; ++levels; }
  return levels;
}
}
