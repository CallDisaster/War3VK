#pragma once
#include "scene_experiment.h"
#include "../rt/core/direct_query.h"
#include "../rt/film_timers.h"
namespace warvk::cinema {
class DirectLighting : public FilmGeometry {
public:
  DirectLighting(const rt::core::RayDevice&,bool filmMeasured);
  void reset();
  void targets(CinemaGpu&,const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth);
  bool coverageEnabled(const Look&) const;
  void coverageTargets(CinemaGpu&,const Rc<DxvkImageView>& depth);
  void light(CinemaGpu&,const Look&,const Rc<DxvkImageView>& transmittance,const Rc<DxvkImageView>& skyView,const Rc<DxvkImageView>& cloudDisc,const Rc<DxvkImageView>& environment,const Rc<DxvkImageView>& importance,
             Vector4 reference,rt::FilmTimers*);
  std::array<float,4> referenceAfterCapture() const {return query->referenceAfterCapture();}
  // Reference colour follows the same spatial post filters for non-set pixels.
  Image legacy;
  bool fillWitness=false,exportPixels=false;
  Image rasterWitness;
  const void* termData() const {return ready()?query->termData():nullptr;}
  const Image& fillImage() const {return computedFill;}
  const Image& lightingImage() const {return reconstruct?filtered:result;}
  void resolve(CinemaGpu&,const Rc<DxvkImageView>& color,rt::FilmTimers*);
  void protect(CinemaGpu&,const Rc<DxvkImageView>& color);
  void enqueueAudit(CinemaGpu&);
  void finishAudit(double time);
  void writeBudget(const fs::path&,double) const;
  const Image& mask() const {return surface[0];}
  bool ready() const {return query && !poses.empty();}
private:
  rt::core::RayDevice device;
  bool dumpPixels=false,measured,gateNormals=true;
  uint64_t peakUsed=0,peakReserved=0;
  int auditQuality=0;
  bool previousComparison=false,previousOldFill=false,reconstruct=false;
  float displayShoulder=1;
  fs::path auditDir;
  std::array<Image,6> surface,coverage;
  Image coverageDepth,filterColour;
  bool previousCoverage=false,previousParallel=false;
  VkImageView previousBeam=VK_NULL_HANDLE;
  std::array<Image,3> d2Material;
  Image result,filtered,audit,computedFill,bounceIrradiance;
  Rc<DxvkBuffer> readback;
  Rc<rt::core::TriangleScene> geometry;
  Rc<rt::core::DirectQuery> query;
};
}
