#pragma once
#include "gltf_loader.h"
#include "cinema_gpu.h"
#include "../rt/core/indexed_scene.h"
#include <fstream>

namespace warvk::cinema {
struct DrawBounds {
  Vector4 lo{},hi{};
  static DrawBounds from(const Primitive&);
  bool visible(const Matrix4& clip) const;
};
class FilmGeometry {
public:
  void resetGeometry();
  uint32_t primitive(const Primitive&,const Pixels*,const Rc<DxvkImageView>&);
  void instance(uint32_t mesh,const Matrix4&,Vector4 tint={1,1,1,1});
  std::vector<rt::core::PosedMesh> poses;
protected:
  explicit FilmGeometry(bool reference):keepReference(reference){}
  bool keepReference;
  rt::core::IndexedSet source;
  std::vector<Rc<DxvkImageView>> views;
  std::vector<bool> canReject;
};
class SceneExperiment : public FilmGeometry {
public:
  SceneExperiment(fs::path dir,const rt::core::RayDevice* device);
  void reset();
  void copyDepth(CinemaGpu&,const Rc<DxvkImageView>&);
  void finish(CinemaGpu&,const std::function<void()>& settle,const Look&,uint32_t frame);
  bool traces() const {return ray!=nullptr;}
private:
  const rt::core::RayDevice* ray;
  fs::path output;
  dxvk::Rc<rt::core::IndexedQuery> query;
  Rc<DxvkBuffer> depth;
  std::vector<rt::core::PosedMesh> previous;
  uint32_t width=0,height=0;
};
}
