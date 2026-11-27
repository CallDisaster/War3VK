#include "volumetric_clouds_pass.h"
#include "cinematic_director.h"
#include <fstream>
#include <war3_cloud_noise_gen.h>
#include <warvk_environment.h>
#include <warvk_spectral_cloud.h>
#include <warvk_spectral_sea.h>
#include <warvk_spectral_sea_environment.h>
#include <warvk_spectral_billows.h>
#include <warvk_spectral_sea_irradiance.h>
#include <warvk_spectral_environment.h>
#include <warvk_rt_importance.h>
#include <war3_volumetric_clouds.h>
#include <war3_volumetric_clouds_temporal.h>
#include <war3_volumetric_clouds_composite.h>
namespace warvk::cinema {
void VolumetricCloudsPass::recordInputs(const fs::path& file) {
  inputTrace=std::make_unique<InputTrace>();inputTrace->file=file;
}
VolumetricCloudsPass::~VolumetricCloudsPass() {
  if(inputTrace){
    std::ofstream out(inputTrace->file,std::ios::binary);
    auto path=inputTrace->file;
    std::ofstream bindings(path+=L".bindings.jsonl");
    for(const auto& frame:inputTrace->frames){
      out.write(reinterpret_cast<const char*>(&frame.uniform),sizeof(frame.uniform));
      bindings<<"{\"sampler_index\":"<<frame.samplerIndex<<",\"bindings_2_to_9\":[";
      for(size_t i=0;i<frame.images.size();++i){
        const auto& v=frame.images[i];
        if(i)bindings<<',';
        bindings<<'['<<v[0]<<','<<v[1]<<','<<v[2]<<']';
      }
      if(frame.seaImages[0][0]){
        bindings<<"],\"bindings_13_14\":[";
        for(unsigned i=0;i<2;i++){
          const auto& v=frame.seaImages[i];
          if(i)bindings<<',';
          bindings<<'['<<v[0]<<','<<v[1]<<','<<v[2]<<']';
        }
      }
      bindings<<"]}\n";
    }
  }
}
void VolumetricCloudsPass::prepareNoise(CinemaGpu& gpu) {
  auto rgba=[&](uint32_t w,uint32_t h,uint32_t d=1){return gpu.image({w,h,d},VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT);};
  if (!base.image) {base=rgba(128,128,128); detail=rgba(32,32,32); weather=rgba(512,512);}
  if (version!=gpu.shaders.revision()) {
    gpu.store(8,base); gpu.store(9,detail); gpu.store(10,weather);
    gpu.dispatch(gpu.shaders.get("war3_cloud_noise_gen.comp",war3_cloud_noise_gen,std::size(war3_cloud_noise_gen)),{16,16,32});
    version=gpu.shaders.revision(); invalidate();
  }
}
void VolumetricCloudsPass::prepareFields(CinemaGpu& gpu,const Look& look,const SkyAtmospherePass& sky) {
  if(!look.sea){prepareNoise(gpu);return;}
  if(!billows.image)
    billows=gpu.image({1024,1024,1},VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT,true);
  if(billowVersion!=gpu.shaders.revision()){
    gpu.store(8,billows);
    gpu.dispatch(gpu.shaders.get("warvk_spectral_billows.comp",warvk_spectral_billows,std::size(warvk_spectral_billows)),{128,128,1});
    billowVersion=gpu.shaders.revision();
  }
  if(!seaIrradiance.image)
    seaIrradiance=gpu.image({32,17,1},VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT,true);
  gpu.sample(3,sky.diffuseSkyView());
  gpu.store(8,seaIrradiance);
  gpu.dispatch(gpu.shaders.get("warvk_spectral_sea_irradiance.comp",warvk_spectral_sea_irradiance,std::size(warvk_spectral_sea_irradiance)),{4,3,1});
  gpu.sample(13,billows.sampled);
  gpu.sample(14,seaIrradiance.sampled);
}
// Run the film's cloud integrator on a sun-centred square. Its alpha is the
// surviving beam. This view has no terrain, history, camera jitter or colour composite.
const Rc<DxvkImageView>& VolumetricCloudsPass::probe(CinemaGpu& gpu,const Look& look,
    const SkyAtmospherePass& sky,Vector4 reference) {
  constexpr uint32_t size=32;
  if(!disc.image) {
    disc=gpu.image({size,size,1},VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,true);
    discDistance=gpu.image({size,size,1},VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT);
    clearDepth=gpu.image({size,size,1},VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    VkClearValue clear{};clear.color.float32[0]=1;
    clear.color.float32[3]=1;
    gpu.ctx->clearRenderTarget(disc.target,VK_IMAGE_ASPECT_COLOR_BIT,clear,0);
    gpu.ctx->clearRenderTarget(clearDepth.target,VK_IMAGE_ASPECT_COLOR_BIT,clear,0);
  }
  if(!look.clouds) return disc.sampled; // The direct shader takes the clear-sky branch.
  prepareFields(gpu,look,sky);
  auto f=look.u;
  CameraSettings settings;
  settings.legacyMirror=true; // The solar-disc sampling shader uses this local basis.
  settings.eye={0,0,0,1};settings.target={f.sun.x,f.sun.y,f.sun.z,1};
  settings.fov=2*f.sun.w*57.29577951f;settings.nearZ=1;settings.farZ=4;
  SceneCamera camera{};camera.width=camera.height=size;camera.projection[11]=1;
  cinematicCamera(camera,settings);
  Matrix4 view,projection;
  std::memcpy(view.data,camera.view.data(),64);std::memcpy(projection.data,camera.projection.data(),64);
  f.viewProj=projection*view;
  // The stock sky-depth ray only needs the difference of two unprojections.
  // Keep the inverse eye-relative to preserve angular precision at large world XYZ.
  f.invViewProj=inverse(f.viewProj);
  Matrix4 translate;translate[3]={-reference.x,-reference.y,-reference.z,1};
  f.viewProj=f.viewProj*translate;
  f.viewport={-.5f,-.5f,float(size),float(size)}; f.depthRange={0,1,1,1};
  f.eyeTime={reference.x,reference.y,reference.z,f.eyeTime.w};
  f.cloudQuality.z=f.cloudQuality.w=0; f.film.z=f.film.w=float(size);
  gpu.uniform(0,&f,sizeof(f));gpu.sample(2,clearDepth.sampled);
  gpu.sample(3,sky.skyViewLutView());gpu.sample(4,sky.transmittanceLutView());
  gpu.sample(5,base.sampled);gpu.sample(6,detail.sampled);gpu.sample(7,weather.sampled);
  gpu.store(8,disc);gpu.store(9,discDistance);
  if(look.spectral)sky.cloudLighting(gpu,look.cloudDiagnostic,look.sea?&*look.sea:nullptr);
  auto shader=look.sea?gpu.shaders.get("warvk_spectral_sea.comp",warvk_spectral_sea,std::size(warvk_spectral_sea))
    :look.spectral?gpu.shaders.get("warvk_spectral_cloud.comp",warvk_spectral_cloud,std::size(warvk_spectral_cloud))
    :gpu.shaders.get("war3_volumetric_clouds.comp",war3_volumetric_clouds,std::size(war3_volumetric_clouds));
  gpu.dispatch(shader,{size/8,size/8,1});
  return disc.sampled;
}
const Image& VolumetricCloudsPass::environment(CinemaGpu& gpu,const Look& look,Vector4 reference,const SkyAtmospherePass& primary,rt::FilmTimers* timers){
  constexpr uint32_t width=512,height=256;
  if(!environmentMap.image)
    environmentMap=gpu.image({width,height,1},VK_FORMAT_R16G16B16A16_SFLOAT,
      VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,true,10);
  auto frame=look.u;
  frame.eyeTime={reference.x,reference.y,reference.z,look.u.eyeTime.w};
  frame.cloudQuality.z=frame.cloudQuality.w=0;
  gpu.uniform(0,&frame,sizeof(frame));
  referenceSky.update(gpu,frame,false,look.spectral?&*look.spectral:nullptr,timers,&primary,look.catalog?&*look.catalog:nullptr);
  prepareFields(gpu,look,referenceSky);
  gpu.sample(2,clearDepth.sampled);
  gpu.sample(3,referenceSky.environmentSkyView());gpu.sample(4,referenceSky.transmittanceLutView());
  gpu.sample(5,base.sampled);gpu.sample(6,detail.sampled);gpu.sample(7,weather.sampled);
  gpu.store(8,environmentMap);
  if(look.spectral)referenceSky.cloudLighting(gpu,look.cloudDiagnostic,look.sea?&*look.sea:nullptr);
  auto envShader=look.sea?gpu.shaders.get("warvk_spectral_sea_environment.comp",warvk_spectral_sea_environment,std::size(warvk_spectral_sea_environment))
    :look.spectral?gpu.shaders.get("warvk_spectral_environment.comp",warvk_spectral_environment,std::size(warvk_spectral_environment))
    :gpu.shaders.get("warvk_environment.comp",warvk_environment,std::size(warvk_environment));
  gpu.dispatch(envShader,
               {width/8,height/8,1});
  gpu.ctx->generateMipmaps(environmentMap.sampled,VK_FILTER_LINEAR);
  if(!directions.image)directions=gpu.image({8192,1,1},VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT,true);
  std::array<int,4> samples{std::max(1,look.skySamples/2),0,0,0};
  gpu.uniform(0,samples.data(),sizeof(samples));gpu.sample(1,environmentMap.sampled);gpu.store(8,directions);
  gpu.dispatch(gpu.shaders.get("warvk_rt_importance.comp",warvk_rt_importance,std::size(warvk_rt_importance)),
    {uint32_t((samples[0]+63)/64),1,1});
  return environmentMap;
}
void VolumetricCloudsPass::run(CinemaGpu& gpu,Look& look,const SkyAtmospherePass& sky,const Rc<DxvkImageView>& color,bool compositeToScene) {
  if(realSeaFrame!=bool(look.sea))invalidate();
  realSeaFrame=bool(look.sea);
  prepareFields(gpu,look,sky);
  auto rgba=[&](uint32_t w,uint32_t h){return gpu.image({w,h,1},VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT);};
  const auto extent=color->image()->info().extent;
  auto w=look.fullRes?extent.width:(extent.width+1)/2, h=look.fullRes?extent.height:(extent.height+1)/2;
  if (!light.image || light.image->info().extent.width!=w || light.image->info().extent.height!=h) {
    light=rgba(w,h); distance=gpu.image({w,h,1},VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT);
    history[0]={}; history[1]={};
    if (!look.fullRes) {history[0]=rgba(w,h); history[1]=rgba(w,h);}
    invalidate();
  }
  auto& f=look.u; f.previousViewProj=previous; f.film.z=float(extent.width); f.film.w=float(extent.height);
  f.cloudQuality.z=float(sequence%64); f.cloudQuality.w=float(historyValid);
  gpu.uniform(0,&f,sizeof(f)); gpu.sample(2,gpu.sceneDepth.sampled);
  gpu.sample(3,sky.skyViewLutView());
  gpu.sample(4,sky.transmittanceLutView()); gpu.sample(5,base.sampled); gpu.sample(6,detail.sampled); gpu.sample(7,weather.sampled);
  gpu.store(8,light); gpu.store(9,distance);
  VkExtent3D groups{(w+7)/8,(h+7)/8,1};
  if(look.spectral)sky.cloudLighting(gpu,look.cloudDiagnostic,look.sea?&*look.sea:nullptr);
  auto shader=look.sea?gpu.shaders.get("warvk_spectral_sea.comp",warvk_spectral_sea,std::size(warvk_spectral_sea))
    :look.spectral?gpu.shaders.get("warvk_spectral_cloud.comp",warvk_spectral_cloud,std::size(warvk_spectral_cloud))
    :gpu.shaders.get("war3_volumetric_clouds.comp",war3_volumetric_clouds,std::size(war3_volumetric_clouds));
  gpu.dispatch(shader,groups);
  if(inputTrace){
    // Record only identities already resolved by this dispatch. No GPU
    // commands, storage retention or I/O until the experiment exits.
    DispatchInputs record{};
    record.uniform=f;
    record.samplerIndex=gpu.linearSamplerIndex();
    const Rc<DxvkImageView>* views[]={&gpu.sceneDepth.sampled,&sky.skyViewLutView(),&sky.transmittanceLutView(),
      &base.sampled,&detail.sampled,&weather.sampled,&light.storage,&distance.storage};
    for(size_t i=0;i<record.images.size();++i){
      const auto& view=*views[i];
      if(!view || (look.sea && i>=3 && i<=5))continue;
      const auto& image=view->image();
      record.images[i]={uintptr_t(image->handle()),uintptr_t(view->handle()),uintptr_t(image->storage().ptr())};
    }
    if(look.sea){
      const Image* fields[]={&billows,&seaIrradiance};
      for(unsigned i=0;i<2;i++){
        const auto& im=*fields[i];
        record.seaImages[i]={uintptr_t(im.image->handle()),uintptr_t(im.sampled->handle()),uintptr_t(im.image->storage().ptr())};
      }
    }
    inputTrace->frames.push_back(record);
  }

  if (!look.fullRes) {
    gpu.sample(1,light.sampled); gpu.sample(2,distance.sampled);
    gpu.sample(3,history[1-(sequence&1)].sampled); gpu.store(8,history[sequence&1]);
    gpu.dispatch(gpu.shaders.get("war3_volumetric_clouds_temporal.comp",war3_volumetric_clouds_temporal,std::size(war3_volumetric_clouds_temporal)),groups);
    historyValid=true;
  }
  ++sequence; previous=f.viewProj;
  if (compositeToScene) composite(gpu,color,look.fullRes);
}
void VolumetricCloudsPass::composite(CinemaGpu& gpu,const Rc<DxvkImageView>& color,bool fullRes){
  auto resolved=fullRes?light.sampled:history[(sequence-1)&1].sampled;
  gpu.snapshot(gpu.sceneColor,color->image()); gpu.sample(1,gpu.sceneColor.sampled); gpu.sample(2,gpu.sceneDepth.sampled); gpu.sample(3,resolved);
  gpu.fullscreen(gpu.shaders.get("war3_volumetric_clouds_composite.frag",war3_volumetric_clouds_composite,std::size(war3_volumetric_clouds_composite)),color);
}
}
