#pragma once
#include "cinema_gpu.h"
#include <memory>

namespace warvk::cinema {
struct CatalogImages;
class CatalogSky {
  std::shared_ptr<CatalogImages> assets;
  struct alignas(16) Uniform {
    Vector4 toEquatorial[3],airglow,emission,look,background,brightFlux;
  } uniform{},previous{};
  uint64_t lastRevision=0;
  Image stellarSource,columns;
public:
  Image dome;
  Rc<DxvkImageView> diffuse,environment;
  bool update(CinemaGpu&,const CatalogSettings&,const FrameUniform&,const Image& atmosphericSky,
              const Image& beam,const Image& pathColumns,const SpectralSettings& atmosphere,
              const CatalogSky* previousProducer,uint64_t revision);
  void bind(CinemaGpu&) const;
};
}

