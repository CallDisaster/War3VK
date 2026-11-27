#pragma once
#include "catalog_sky.h"
#include "../rt/film_timers.h"
namespace warvk::cinema {
class SkyAtmospherePass {
  const bool aerialRequired;
  Image trans, multi, sky;
  std::optional<CatalogSky> catalog;
  uint64_t atmosphereRevision=0;
  struct SpectralTables {
    Image columns,partial,xyz,ambient,inscatter,transfer;
    SpectralSettings previous{};
    bool photographicPrecision=false;
  };
  std::optional<SpectralTables> spectral;
  void updateSpectral(CinemaGpu&,const FrameUniform&,const SpectralSettings&,rt::FilmTimers*,const SkyAtmospherePass*,bool);

  Vector4 previousMedium{}, previousSun{}, previousTint{};
  float previousAltitude=-1, previousGlow=-1;
  uint64_t shaderRevision=0;
public:
  explicit SkyAtmospherePass(bool aerial=true) : aerialRequired(aerial) {}
  void update(CinemaGpu& gpu,const FrameUniform& frame,bool direct=false,const SpectralSettings* settings=nullptr,rt::FilmTimers* timers=nullptr,const SkyAtmospherePass* mediumOwner=nullptr,const CatalogSettings* stars=nullptr,bool photographicPrecision=false);
  void composite(CinemaGpu& gpu,const Rc<DxvkImageView>& color,const Image* ownership=nullptr,float silhouette=0);
  const Rc<DxvkImageView>& skyViewLutView() const {return catalog?catalog->dome.sampled:sky.sampled;}
  const Rc<DxvkImageView>& diffuseSkyView() const {return catalog?catalog->diffuse:sky.sampled;}
  const Rc<DxvkImageView>& environmentSkyView() const {return catalog?catalog->environment:sky.sampled;}
  const Rc<DxvkImageView>& transmittanceLutView() const {return trans.sampled;}
  void cloudLighting(CinemaGpu& gpu,float diagnostic,const CloudSeaSettings* sea=nullptr) const {
    const Vector4 controls[3]={{diagnostic,0,0,0},sea?sea->shape:Vector4{},sea?sea->boundary:Vector4{}};
    gpu.uniform(1,controls,sea?sizeof(controls):sizeof(Vector4));
    gpu.sample(10,spectral->ambient.sampled);gpu.sample(11,spectral->inscatter.sampled);
    gpu.sample(12,spectral->transfer.sampled);
  }
  const Image& ambientSky() const { return spectral->ambient; }
  const Image& absoluteSky() const { return spectral->xyz; }
  const Image& solarBeam() const { return trans; }
  void auditImages(std::vector<const Image*>& out) const {out.insert(out.end(),{&trans,&multi,&sky});}
};
}
