#include "sky_atmosphere_pass.h"
#include <war3_sky_transmittance.h>
#include <war3_sky_multiscatter.h>
#include <war3_sky_view.h>
#include <war3_sky_composite.h>
#include <warvk_aerial.h>
#include <warvk_spectral_columns.h>
#include <warvk_spectral_multiple.h>
#include <warvk_spectral_solar.h>
#include <warvk_spectral_view.h>
#include <warvk_spectral_resolve.h>
#include <warvk_spectral_composite.h>
#include <warvk_catalog_composite.h>
#include <warvk_catalog_resolve.h>
#include <warvk_catalog_multiple.h>
#include <warvk_catalog_view.h>
#include <warvk_catalog_aerial.h>
#include <warvk_catalog_ambient.h>
#include <warvk_spectral_aerial.h>
#include <warvk_spectral_ambient.h>
namespace warvk::cinema {
void SkyAtmospherePass::update(CinemaGpu& gpu,const FrameUniform& f,bool direct,const SpectralSettings* settings,rt::FilmTimers* timers,const SkyAtmospherePass* mediumOwner,const CatalogSettings* stars,bool photographicPrecision) {
  if(!stars)catalog.reset();
  if(settings){
    updateSpectral(gpu,f,*settings,timers,mediumOwner,stars!=nullptr || photographicPrecision);
    if(stars){
      if(!catalog)catalog.emplace();
      if(timers)timers->start(rt::Pass::CatalogDome);
      if(catalog->update(gpu,*stars,f,sky,trans,spectral->columns,*settings,
                         mediumOwner && mediumOwner->catalog?&*mediumOwner->catalog:nullptr,atmosphereRevision)){
        gpu.sample(6,catalog->diffuse);gpu.store(8,spectral->ambient);
        gpu.dispatch(gpu.shaders.get("warvk_catalog_ambient.comp",warvk_catalog_ambient,std::size(warvk_catalog_ambient)),{1,1,1});
      }
      if(timers)timers->stop(rt::Pass::CatalogDome);
    }
    return;
  }
  if(spectral){spectral.reset();trans={};multi={};sky={};shaderRevision=0;}
  bool fresh=!trans.image || shaderRevision!=gpu.shaders.revision();
  if (!trans.image) {
    auto lut=[&](uint32_t w,uint32_t h){return gpu.image({w,h,1},VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT);};
    trans=gpu.image({256,64,1},VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT,direct); multi=lut(32,32); sky=lut(192,108);
  }
  if (fresh || std::memcmp(&f.atmosphere,&previousMedium,16)) {
    gpu.store(8,trans);
    gpu.dispatch(gpu.shaders.get("war3_sky_transmittance.comp",war3_sky_transmittance,std::size(war3_sky_transmittance)),{32,8,1});
    gpu.sample(4,trans.sampled); gpu.store(8,multi);
    gpu.dispatch(gpu.shaders.get("war3_sky_multiscatter.comp",war3_sky_multiscatter,std::size(war3_sky_multiscatter)),{4,4,1});
    previousMedium=f.atmosphere; fresh=true;
  }
  float h=std::clamp(f.altitude.x+(f.eyeTime.z-f.altitude.y)*f.altitude.z,.05f,99.9f);
  if (fresh || h!=previousAltitude || f.aerial.z!=previousGlow || std::memcmp(&previousSun,&f.sun,16) || std::memcmp(&previousTint,&f.sunTint,16)) {
    gpu.sample(4,trans.sampled); gpu.sample(5,multi.sampled); gpu.store(8,sky);
    gpu.dispatch(gpu.shaders.get("war3_sky_view.comp",war3_sky_view,std::size(war3_sky_view)),{24,14,1});
    previousSun=f.sun; previousTint=f.sunTint; previousAltitude=h; previousGlow=f.aerial.z;
  }
  shaderRevision=gpu.shaders.revision();
}
void SkyAtmospherePass::updateSpectral(CinemaGpu& gpu,const FrameUniform& f,
    const SpectralSettings& s,rt::FilmTimers* timers,const SkyAtmospherePass* mediumOwner,bool photographicPrecision) {
  auto dispatch=[&](rt::Pass pass,const Rc<DxvkShader>& shader,VkExtent3D shape){
    if(timers)timers->start(pass);
    gpu.dispatch(shader,shape);
    if(timers)timers->stop(pass);
  };
  const uint32_t groups=(uint32_t(s.layer.w)+3)/4;
  bool fresh=!spectral || spectral->previous.layer.w!=s.layer.w || spectral->photographicPrecision!=photographicPrecision;
  auto lut=[&](uint32_t w,uint32_t h,uint32_t d=1,VkFormat format=VK_FORMAT_R16G16B16A16_SFLOAT,bool stable=false){
    return gpu.image({w,h,d},format,VK_IMAGE_USAGE_STORAGE_BIT,stable);
  };
  if(fresh){
    spectral.emplace();
    spectral->photographicPrecision=photographicPrecision;
    auto skyFormat=photographicPrecision?VK_FORMAT_R32G32B32A32_SFLOAT:VK_FORMAT_R16G16B16A16_SFLOAT;
    if(!mediumOwner){
      spectral->columns=lut(1024,256,1,VK_FORMAT_R32G32B32A32_SFLOAT);
      multi=lut(photographicPrecision?104:64,32,groups);
      trans=lut(2048,128,1,VK_FORMAT_R16G16B16A16_SFLOAT,true);
    }
    spectral->partial=lut(256,160,groups,VK_FORMAT_R32G32B32A32_SFLOAT);
    spectral->ambient=lut(2,1,1,skyFormat);
    spectral->xyz=lut(256,160,1,VK_FORMAT_R32G32B32A32_SFLOAT);
    sky=lut(256,160,1,skyFormat);
    if (aerialRequired) {
      spectral->inscatter=lut(96,64,16);spectral->transfer=lut(96,64,16);
    }
  }
  if(mediumOwner && (fresh || trans.image.ptr()!=mediumOwner->trans.image.ptr())){
    spectral->columns=mediumOwner->spectral->columns;
    trans=mediumOwner->trans;multi=mediumOwner->multi;fresh=true;
  }
  auto& prev=spectral->previous;
  fresh=fresh || shaderRevision!=gpu.shaders.revision();
  bool medium=fresh || (photographicPrecision && f.sun.w!=previousSun.w) || std::memcmp(&s.air,&prev.air,sizeof(Vector4)*3)
    || s.camera.y!=prev.camera.y || s.camera.w!=prev.camera.w
    || std::memcmp(&s.profile,&prev.profile,sizeof(Vector4)) || std::memcmp(&s.sulfate,&prev.sulfate,sizeof(Vector4));
  float altitude=std::clamp(f.altitude.x+(f.eyeTime.z-f.altitude.y)*f.altitude.z,s.layer.y+.0001f,99.99f);
  bool view=medium || previousAltitude!=altitude || std::memcmp(&previousSun,&f.sun,16);
  bool exposure=prev.camera.x!=s.camera.x || prev.camera.z!=s.camera.z;
  if(!view && !exposure)return;
  ++atmosphereRevision;
  gpu.uniform(3,&s,sizeof(s));
  if(medium && !mediumOwner){
    gpu.store(8,spectral->columns);
    dispatch(rt::Pass::SpectralColumns,gpu.shaders.get("warvk_spectral_columns.comp",warvk_spectral_columns,std::size(warvk_spectral_columns)),{128,16,1});
    gpu.sample(1,spectral->columns.sampled);gpu.store(8,multi);
    dispatch(rt::Pass::SpectralMultiple,photographicPrecision
      ?gpu.shaders.get("warvk_catalog_multiple.comp",warvk_catalog_multiple,std::size(warvk_catalog_multiple))
      :gpu.shaders.get("warvk_spectral_multiple.comp",warvk_spectral_multiple,std::size(warvk_spectral_multiple)),
      {photographicPrecision?13u:8u,8,groups});
    gpu.store(8,trans);
    dispatch(rt::Pass::SpectralSolar,gpu.shaders.get("warvk_spectral_solar.comp",warvk_spectral_solar,std::size(warvk_spectral_solar)),{256,16,1});
  }
  gpu.sample(1,spectral->columns.sampled);gpu.sample(5,multi.sampled);
  if(view){
    gpu.store(8,spectral->partial);
    dispatch(rt::Pass::SpectralView,photographicPrecision
      ?gpu.shaders.get("warvk_catalog_view.comp",warvk_catalog_view,std::size(warvk_catalog_view))
      :gpu.shaders.get("warvk_spectral_view.comp",warvk_spectral_view,std::size(warvk_spectral_view)),{32,20,groups});
  }
  if (aerialRequired) {
    gpu.store(8,spectral->inscatter);gpu.store(9,spectral->transfer);
    dispatch(rt::Pass::SpectralAerial,photographicPrecision
      ?gpu.shaders.get("warvk_catalog_aerial.comp",warvk_catalog_aerial,std::size(warvk_catalog_aerial))
      :gpu.shaders.get("warvk_spectral_aerial.comp",warvk_spectral_aerial,std::size(warvk_spectral_aerial)),{12,16,16});
  }
  gpu.sample(5,spectral->partial.sampled);gpu.store(8,sky);gpu.store(9,spectral->xyz);
  dispatch(rt::Pass::SpectralResolve,photographicPrecision?gpu.shaders.get("warvk_catalog_resolve.comp",warvk_catalog_resolve,std::size(warvk_catalog_resolve)):gpu.shaders.get("warvk_spectral_resolve.comp",warvk_spectral_resolve,std::size(warvk_spectral_resolve)),{32,20,1});
  gpu.sample(6,sky.sampled);gpu.store(8,spectral->ambient);
  dispatch(rt::Pass::SpectralAmbient,photographicPrecision?gpu.shaders.get("warvk_catalog_ambient.comp",warvk_catalog_ambient,std::size(warvk_catalog_ambient)):gpu.shaders.get("warvk_spectral_ambient.comp",warvk_spectral_ambient,std::size(warvk_spectral_ambient)),{1,1,1});
  previousSun=f.sun;previousAltitude=altitude;prev=s;shaderRevision=gpu.shaders.revision();
}
void SkyAtmospherePass::composite(CinemaGpu& gpu,const Rc<DxvkImageView>& color,const Image* ownership,float silhouette) {
  gpu.snapshot(gpu.sceneColor,color->image()); gpu.sample(1,gpu.sceneColor.sampled); gpu.sample(2,gpu.sceneDepth.sampled);
  gpu.sample(4,trans.sampled); gpu.sample(6,sky.sampled);
  if(spectral){
    gpu.sample(10,spectral->inscatter.sampled);gpu.sample(11,spectral->transfer.sampled);
    if(catalog){
      catalog->bind(gpu);
      gpu.fullscreen(gpu.shaders.get("warvk_catalog_composite.frag",warvk_catalog_composite,std::size(warvk_catalog_composite)),color);
    }else gpu.fullscreen(gpu.shaders.get("warvk_spectral_composite.frag",warvk_spectral_composite,std::size(warvk_spectral_composite)),color);
    return;
  }
  if(ownership){
    Vector4 strength{silhouette,0,0,0};
    gpu.uniform(3,&strength,sizeof(strength));gpu.sample(7,ownership->sampled);
    gpu.fullscreen(gpu.shaders.get("warvk_aerial.frag",warvk_aerial,std::size(warvk_aerial)),color);
    return;
  }
  gpu.fullscreen(gpu.shaders.get("war3_sky_composite.frag",war3_sky_composite,std::size(war3_sky_composite)),color);
}
}
