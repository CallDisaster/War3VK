#include "nextgen_runtime.h"
#include "game_sky.h"
#include <war3_cinematic_grade.h>
#include <warvk_spectral_import.h>
#include <warvk_spectral_linear.h>
#include <warvk_spectral_bloom.h>
#include <warvk_spectral_glare.h>
#include <warvk_spectral_grade.h>
#include <warvk_spectral_mist.h>
#include <warvk_spectral_mist_resolve.h>
#include <warvk_spectral_exposure.h>
#include <warvk_catalog_exposure.h>
#include <warvk_catalog_glare.h>
#include <warvk_catalog_grade.h>
#include <cstdio>
#include <cmath>
namespace warvk::cinema {
NextGenRuntime::NextGenRuntime(Config c,const Rc<DxvkDevice>& d,const Rc<DxvkContext>& ctx)
: config(std::move(c)), director(config.current), gpu(d,ctx), look(config.current.look) {
  if(config.current.rayDirect)if(auto dir=_wgetenv(L"WARVK_RT_EXPORT"))radianceExport=std::make_unique<CloudTrace>(dir,true);
  if(auto file=_wgetenv(L"WARVK_CLOUD_INPUT_LOG"))clouds.recordInputs(file);
  if(auto directory=_wgetenv(L"WARVK_CLOUD_TRACE")) {
    traceOwner=std::make_unique<CloudTrace>(directory);
    if(auto first=_wgetenv(L"WARVK_CLOUD_TRACE_LATE")) {
      lateTrace=true;traceFirst=std::max(1,::_wtoi(first));
    }
    gpu.traceSnapshots=!lateTrace;
  }
  if(auto flag=_wgetenv(L"WARVK_RT_CAMERA_CULL")) gltf.cameraCull=std::wstring_view(flag)==L"1";
  const wchar_t* value = _wgetenv(L"WARVK_RT_FILM_TIMERS");
  if (value ? std::wstring_view(value)==L"1" : config.current.source.flag("stageATimers"))
    timerOwner = std::make_unique<rt::FilmTimers>(d);
}
std::optional<Config> NextGenRuntime::openConfig(uint32_t pid) {
  try {
    auto path=discoverConfig(pid); if (path.empty()) return {};
    auto cfg=loadConfig(path); if (!cfg.enabled) return {};
    std::fprintf(stderr,"Cinema enabled: %s\n",path.u8string().c_str());
    return cfg;
  } catch (const std::exception& e) {std::fprintf(stderr,"Cinema config: %s\n",e.what()); return {};}
}
void NextGenRuntime::beginFrame() {
  if(traceOwner) {
    ++traceFrame;
    trace=traceFrame>=traceFirst?traceOwner.get():nullptr;
  }
  if (timerOwner) {
    timers = director.willCapture() ? timerOwner.get() : nullptr;
    if (timers) timers->begin();
  }
  if (!sceneLoaded) {
    sceneLoaded=true;
    try {
      if (timerOwner) {
        const auto start = Clock::now();
        gltf.stage(loadScene(config.current));
        timerOwner->coldLoadMs = std::chrono::duration<double,std::milli>(Clock::now()-start).count();
      } else gltf.stage(loadScene(config.current));
    }
    catch (const std::exception& e) { std::fprintf(stderr,"Cinema scene: %s\n",e.what()); throw; }
  }
  if (config.poll([&](const Config& c){
    if (c.enabled) {
      Timeline timeline(c);
      if(gltf.direct && !config.sceneChanged(c))director.configure(c,std::move(timeline));
      else{
        auto scene=loadScene(c);
        director.configure(c,std::move(timeline));gltf.stage(std::move(scene));
      }
    }
  })) clouds.invalidate();
  if(mistShadow.depth){mistShadow.depth=nullptr;mistShadow.count=0;mistShadow.sunAgreement=-1;}
  preWaterDone=false;afterUiBoundary=false;hdrActive=false;hdrBloomStrength=0;
  world=enabled(); validCamera=false;
  if (world) look=director.begin(config.current);
  if(world && director.actor)director.actor->beginWorld();
  if(world && look.spectral){
    opticalExposure=look.spectral->camera.x;
    // A fixed scene unit preserves the calibration of authored fires, stars and emission.
    look.spectral->camera.x=1.f/1228.8f;
    look.u.sunTint.w=120000.f*look.spectral->camera.x;
  }
  if(world && gltf.direct && look.writeTerm && look.term>0 && look.term<=7 && config.current.capture.enabled){
    if(!termExport){
      fs::create_directories(config.current.capture.output);
      termExport=std::make_unique<CloudTrace>(config.current.capture.output,false,true);
    }
  }else if(termExport)termExport.reset();
  if (world) gpu.shaders.poll(config.current);
}
void NextGenRuntime::resolve(scene::FramePacket& frame,scene::ShadowPacket& shadow,uint32_t width,uint32_t height) {
  if (look.camera.enabled) {
    if (!frame.hasCamera) {
      frame.camera=drawCamera; frame.camera.width=width; frame.camera.height=height;frame.camera.maxZ=1;
      frame.hasCamera=true;
    }
    if (config.current.hideUi) {
      frame.camera.x=0; frame.camera.y=0; frame.camera.width=width; frame.camera.height=height;
    }
    cinematicCamera(frame.camera,look.camera);
  }
  if (frame.hasCamera) camera(frame.camera);
  auto& l=shadow.lighting;
  shadow.hasLighting=true;l.sunEnabled=1;l.celestialMotionEnabled=l.timeColorGradingEnabled=0;
  l.clockMode=1;l.renderTimeHours=look.sunTime;
  l.sunDirection={-look.u.sun.x,-look.u.sun.y,-look.u.sun.z,0};
  if (look.shadowElevation>-900) {
    // A shot may cast its shadows from another elevation than the sky's sun: the shadow pass
    // needs a light from above the horizon, and a sunrise crosses it.
    const float e=look.shadowElevation*0.01745329252f, a=look.sunAzimuth*0.01745329252f;
    l.sunDirection={-std::cos(e)*std::cos(a),-std::cos(e)*std::sin(a),-std::sin(e),0};
  }
  if (look.shadowStrength>=0) l.shadowStrength=look.shadowStrength;
  l.sunColor={look.u.sunTint.x,look.u.sunTint.y,look.u.sunTint.z,0};
  // Physical sky sun intensity (~10-15) must be normalized for War3's legacy shadow/Froxel range (~0-2).
  l.sunIntensity=look.legacySun>=0?look.legacySun:std::clamp(look.u.sunTint.w*0.14f,0.0f,2.0f);
  if (look.volumetricOverride) {
    shadow.hasVolumetric=true;auto& v=shadow.volumetric;
    v.enabled=1;v.intensity=look.volume.x;v.density=look.volume.y;
    v.skyThreshold=.55f+2*look.volume.z;
  }
  if (frame.hasBloom || look.bloom>0) {
    if (!frame.hasBloom) {frame.bloom.threshold=.8f;frame.bloom.softKnee=.5f;}
    frame.hasBloom=true;frame.bloom.intensity=look.bloom;frame.bloom.exposure=1;
    frame.bloom.acesToneMap=0;frame.bloom.useSrgb=1;
    if(look.spectral){hdrBloomStrength=frame.bloom.intensity;frame.hasBloom=false;}
  }
}
bool NextGenRuntime::camera(const Camera& c) {
  if (!world || !setSkyCamera(look.u,c,look.camera.legacyMirror)) return false;
  validCamera=true; return true;
}
bool setSkyCamera(FrameUniform& f,const Camera& c,bool legacyMirror) {
  if (!c.width || !c.height || c.maxZ<=c.minZ) return false;
  Matrix4 v,p; std::memcpy(v.data,c.view.data(),64); std::memcpy(p.data,c.projection.data(),64);
  auto project=p*v; float det=determinant(project);
  if (!std::isfinite(det) || !det || p[0].z || p[1].z || p[0].w || p[1].w) return false;
  auto z=[&](float ndc){return std::abs((p[3].z-ndc*p[3].w)/(ndc*p[2].w-p[2].z));};
  float a=z(.25f),b=z(.75f); if (!std::isfinite(a)||!std::isfinite(b)||a==b) return false;
  auto inv=inverse(project); auto eye=inverse(v)[3];
  if (!std::isfinite(eye.w)||std::abs(eye.w)<1e-8f) return false;
  for(auto& row:inv.data) for(float x:row.data) if(!std::isfinite(x)) return false;
  f.viewProj=project; f.invViewProj=inv;
  float t=f.eyeTime.w; f.eyeTime=eye/eye.w; f.eyeTime.w=t;
  f.viewport={float(c.x),float(c.y),float(c.width),float(c.height)};
  f.altitude.w=!legacyMirror && determinant(v)<0 ? -p[2].w : p[2].w; // Screen winding includes the camera basis.
  f.depthRange={c.minZ,1/(c.maxZ-c.minZ),a<b?c.maxZ:c.minZ,a<b?1.f:-1.f};
  return true;
}
void NextGenRuntime::prepareSky() {
  if (!validCamera) return;
  if (timers) { timers->beginGpu(); timers->start(rt::Pass::Sky); }
  gpu.uniform(0,&look.u,sizeof(look.u)); sky.update(gpu,look.u,bool(gltf.direct),look.spectral?&*look.spectral:nullptr,timers,nullptr,look.catalog?&*look.catalog:nullptr);
  if (timers) timers->stop(rt::Pass::Sky);
}
void NextGenRuntime::compose(const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth) {
  if (!validCamera) return;
  prepareSky(); gpu.snapshot(gpu.sceneDepth,depth->image());
  if (look.sky) {
    if (timers) timers->start(rt::Pass::Sky);
    if(gltf.direct && gltf.direct->ready())sky.composite(gpu,gltf.direct->legacy.target);
    sky.composite(gpu,color,gltf.direct && gltf.direct->ready() && look.term!=8?&gltf.direct->mask():nullptr,look.silhouette);
    if(trace && !lateTrace){
      trace->image(gpu,"pre_sky_snapshot",gpu.sceneColor.image);
      trace->image(gpu,"post_sky",color->image());
      trace->image(gpu,"depth",gpu.sceneDepth.image);
      std::vector<const Image*> lut;sky.auditImages(lut);
      const char* names[]={"transmittance","multi","sky_view"};
      for(size_t i=0;i<lut.size();++i)trace->image(gpu,names[i],lut[i]->image);
    }
    if (timers) timers->stop(rt::Pass::Sky);
  }
  if (look.clouds) {
    if (timers) timers->start(rt::Pass::Clouds);
    clouds.run(gpu,look,sky,color);
    if(trace && !lateTrace) {
      trace->frameUniform(look.u);
      trace->image(gpu,"cloud_background_snapshot",gpu.sceneColor.image);
      std::vector<const Image*> images;
      std::vector<const char*> names;
      clouds.auditImages(images,look.fullRes,&names);
      for(size_t i=0;i<images.size();++i)trace->image(gpu,names[i],images[i]->image);
      trace->image(gpu,"cloud_composite",color->image());
    }
    if(gltf.direct && gltf.direct->ready())
      clouds.composite(gpu,gltf.direct->legacy.target,look.fullRes);
    if (timers) timers->stop(rt::Pass::Clouds);
  } else clouds.invalidate();
  gpu.ctx->beginExternalRendering();
}
void NextGenRuntime::beginHdr(const Rc<DxvkImageView>& color){
  const auto extent=color->image()->info().extent;
  const VkFormat linearFormat=look.catalog?VK_FORMAT_R32G32B32A32_SFLOAT:VK_FORMAT_R16G16B16A16_SFLOAT;
  if(!hdrWorld.image || hdrLinear.image->info().format!=linearFormat || hdrWorld.image->info().extent.width!=extent.width || hdrWorld.image->info().extent.height!=extent.height){
    const auto usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    hdrWorld=gpu.image(extent,linearFormat,usage);
    uint32_t levels=1;
    for(auto dim=std::max(extent.width,extent.height);dim>1 && levels<7;dim/=2)++levels;
    hdrLinear=gpu.image(extent,linearFormat,usage,false,levels);
    hdrBloom={};
  }
  gpu.snapshot(nativeInput,color->image());
  gpu.sample(1,nativeInput.sampled);
  gpu.fullscreen(gpu.shaders.get("warvk_spectral_import.frag",warvk_spectral_import,std::size(warvk_spectral_import)),hdrWorld.target);
  hdrActive=true;
}
void NextGenRuntime::preWater(const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth) {
  if (!validCamera || preWaterDone) return;
  static const scene::PointLights noLights{};
  const auto& lights=frameShadow && frameShadow->hasPointLights ? frameShadow->pointLights : noLights;
  prepareSky();
  if(look.spectral && !hdrActive)beginHdr(color);
  if (timers) timers->start(rt::Pass::SetTotal);
  gltf.renderOpaque(gpu,look,sky,lights,worldColor(color),depth,timers);
  if (timers) timers->stop(rt::Pass::SetTotal);
  if(gltf.direct) {
    const Vector4 reference=look.lightReference.value_or(config.current.sceneReference);
    if(timers)timers->start(rt::Pass::DiscProbe);
    const auto& disc=clouds.probe(gpu,look,sky,reference);
    if(timers){timers->stop(rt::Pass::DiscProbe);timers->start(rt::Pass::SkyCapture);}
    auto& environment=clouds.environment(gpu,look,reference,sky,timers);
    if(timers)timers->stop(rt::Pass::SkyCapture);
    if(trace && !lateTrace)trace->image(gpu,"disc",disc->image());
    gltf.direct->light(gpu,look,sky.transmittanceLutView(),sky.skyViewLutView(),disc,environment.sampled,clouds.importance().sampled,reference,timers);
    gpu.uniform(0,&look.u,sizeof(look.u));
  }
  if(gltf.experiment) gltf.experiment->copyDepth(gpu,depth);
  preWaterDone=true; gpu.ctx->beginExternalRendering();
}
void NextGenRuntime::grade(const Rc<DxvkImageView>& color) {
  if (!validCamera) return;
  if(hdrActive){gradeHdr(color);return;}
  if (timers) timers->start(rt::Pass::Grade);
  gpu.uniform(0,&look.u,sizeof(look.u));
  gpu.snapshot(gpu.sceneColor,color->image());gpu.sample(1,gpu.sceneColor.sampled);
  if(trace && !lateTrace)trace->image(gpu,"grade_input",gpu.sceneColor.image);
  gpu.fullscreen(gpu.shaders.get("war3_cinematic_grade.frag",war3_cinematic_grade,std::size(war3_cinematic_grade)),color);
  gpu.ctx->beginExternalRendering();
  if (timers) timers->stop(rt::Pass::Grade);
}
void NextGenRuntime::applyMist(){
  const auto extent=hdrWorld.image->info().extent;
  const VkExtent3D cells{(extent.width+7)/8,(extent.height+7)/8,65};
  if(!fogGrid.image || fogGrid.image->info().extent.width!=cells.width ||
      fogGrid.image->info().extent.height!=cells.height)
    fogGrid=gpu.image(cells,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT);
  struct alignas(16) MistUniform {
    std::array<Matrix4,4> lightView;
    std::array<MistVolume,8> volumes;
    Vector4 medium,shadow;
  } data{mistShadow.matrices,look.mist->volumes,look.mist->medium,
         {float(mistShadow.count),float(look.mist->unshadowedControl),0,0}};
  if(timers)timers->start(rt::Pass::SummitMist);
  gpu.afterExternalWrites();gpu.sampler();gpu.uniform(0,&look.u,sizeof(look.u));
  gpu.uniform(3,&data,sizeof(data));gpu.sample(4,sky.transmittanceLutView());
  if(mistShadow.depth)gpu.sample(5,mistShadow.depth);
  else gpu.sample(5,nullptr); // DXVK supplies a typed dummy descriptor
  gpu.store(8,fogGrid);
  gpu.dispatch(gpu.shaders.get("warvk_spectral_mist.comp",warvk_spectral_mist,std::size(warvk_spectral_mist)),
               {(cells.width+7)/8,(cells.height+7)/8,1});
  gpu.snapshot(gpu.sceneColor,hdrWorld.image);gpu.sample(1,gpu.sceneColor.sampled);
  gpu.sample(2,gpu.sceneDepth.sampled);gpu.sample(6,fogGrid.sampled);
  gpu.fullscreen(gpu.shaders.get("warvk_spectral_mist_resolve.frag",warvk_spectral_mist_resolve,std::size(warvk_spectral_mist_resolve)),hdrWorld.target);
  if(timers)timers->stop(rt::Pass::SummitMist);
}
void NextGenRuntime::gradeHdr(const Rc<DxvkImageView>& display){
  if(look.mist && look.mist->medium.x>0 && validCamera)applyMist();
  if(timers)timers->start(rt::Pass::Grade);
  gpu.afterExternalWrites();
  gpu.sample(1,hdrWorld.sampled);
  gpu.fullscreen(gpu.shaders.get("warvk_spectral_linear.frag",warvk_spectral_linear,std::size(warvk_spectral_linear)),hdrLinear.target);
  const Image* scene=&hdrLinear;
  if(hdrBloomStrength>0){
    if(!hdrBloom.image)hdrBloom=gpu.image(display->image()->info().extent,hdrLinear.image->info().format,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    gpu.ctx->generateMipmaps(hdrLinear.sampled,VK_FILTER_LINEAR);
    Vector4 params{hdrBloomStrength,float(hdrLinear.image->info().mipLevels-1),0,0};
    const auto ext=hdrLinear.image->info().extent;
    const VkExtent3D glareSize{(ext.width+3)/4,(ext.height+3)/4,1};
    const auto glareFormat=hdrLinear.image->info().format;
    if(!hdrGlare.image || hdrGlare.image->info().format!=glareFormat ||
       hdrGlare.image->info().extent.width!=glareSize.width || hdrGlare.image->info().extent.height!=glareSize.height)
      hdrGlare=gpu.image(glareSize,glareFormat,VK_IMAGE_USAGE_STORAGE_BIT);
    gpu.uniform(3,&params,sizeof(params));gpu.sample(1,hdrLinear.sampled);gpu.store(8,hdrGlare);
    gpu.dispatch(look.catalog?gpu.shaders.get("warvk_catalog_glare.comp",warvk_catalog_glare,std::size(warvk_catalog_glare))
                             :gpu.shaders.get("warvk_spectral_glare.comp",warvk_spectral_glare,std::size(warvk_spectral_glare)),
                 {(glareSize.width+7)/8,(glareSize.height+7)/8,1});
    gpu.sample(2,hdrGlare.sampled);
    gpu.fullscreen(gpu.shaders.get("warvk_spectral_bloom.frag",warvk_spectral_bloom,std::size(warvk_spectral_bloom)),hdrBloom.target);
    scene=&hdrBloom;
  }
  if(!exposureMeter.image)
    exposureMeter=gpu.image({1,1,1},VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  Vector4 law=look.exposureLaw;
  if(!law.w)law.x=-std::log2(1.2f*opticalExposure);
  gpu.sample(1,sky.absoluteSky().sampled);gpu.store(8,exposureMeter);
  if(look.catalog && look.catalog->photographic){
    const auto& s=*look.catalog;
    Vector4 params[3]={law,s.nightLaw,{s.nightJoinWidth,0,0,0}};
    gpu.uniform(3,params,sizeof(params));
    gpu.dispatch(gpu.shaders.get("warvk_catalog_exposure.comp",warvk_catalog_exposure,std::size(warvk_catalog_exposure)),{1,1,1});
  }else{
    gpu.uniform(3,&law,sizeof(law));
    gpu.dispatch(gpu.shaders.get("warvk_spectral_exposure.comp",warvk_spectral_exposure,std::size(warvk_spectral_exposure)),{1,1,1});
  }
  if(look.spectralMeter && director.willCapture()){

    if(!skyMeter || skyMeterDirectory!=config.current.capture.output){
      skyMeterDirectory=config.current.capture.output;fs::create_directories(skyMeterDirectory);
      skyMeter=std::make_unique<CloudTrace>(skyMeterDirectory,false,false,"spectral.jsonl");
    }
    skyMeter->image(gpu,"exposure",exposureMeter.image);
    skyMeter->image(gpu,"ambient",sky.ambientSky().image);
    skyMeter->image(gpu,"xyz",sky.absoluteSky().image);
    if(look.catalog && _wgetenv(L"WARVK_CATALOG_PHOTOMETRY"))skyMeter->image(gpu,"beam",sky.solarBeam().image);
    skyMeter->image(gpu,"colour",scene->image);
  }
  gpu.sample(1,scene->sampled);gpu.uniform(0,&look.u,sizeof(look.u));
  gpu.sample(2,exposureMeter.sampled);
  const auto gradeShader = look.catalog && look.u.grade.z>1.f
    ? gpu.shaders.get("warvk_catalog_grade.frag",warvk_catalog_grade,std::size(warvk_catalog_grade))
    : gpu.shaders.get("warvk_spectral_grade.frag",warvk_spectral_grade,std::size(warvk_spectral_grade));
  gpu.fullscreen(gradeShader,display);
  gpu.ctx->beginExternalRendering();
  if(timers)timers->stop(rt::Pass::Grade);
}
void NextGenRuntime::exportLighting() {
  if(!gltf.direct || !gltf.direct->ready())return;
  auto& d=*gltf.direct;
  if(termExport){
    bool skyTerm=look.term==7;
    termExport->image(gpu,"term",skyTerm?clouds.panorama().image:d.lightingImage().image);
    if(!skyTerm)termExport->image(gpu,"owner",d.mask().image);
  }
  if(!radianceExport)return;
  radianceExport->image(gpu,"sky",clouds.panorama().image);
  radianceExport->image(gpu,"result",d.lightingImage().image);
  radianceExport->image(gpu,"position",d.mask().image);
  if(d.fillWitness){
    radianceExport->image(gpu,"raster",d.rasterWitness.image);
    radianceExport->image(gpu,"compute",d.fillImage().image);
  }
}
void NextGenRuntime::finishLightingExport(){
  if(!gltf.direct || !gltf.direct->ready())return;
  auto& light=*gltf.direct;
  auto size=light.mask().image->info().extent;
  auto time=director.frameTime();
  if(termExport){
    constexpr const char* names[]={"all","sun","fires","skyDiffuse","skySpecular","bounce","emission","sky"};
    bool dome=look.term==7;
    termExport->finishTerm(names[look.term],dome?clouds.panorama().image->info().extent:size,time,dome);
  }
  if(radianceExport){
    radianceExport->terms(light.termData(),size_t(size.width)*size.height*64);
    radianceExport->finish(time);
  }
}
void NextGenRuntime::captureLateTrace(const Rc<DxvkImage>& color) {
  // Optional diagnostic recorded AFTER the final colour copy. It leaves all
  // original snapshot image usages and cloud command ordering intact.
  trace->frameUniform(look.u);
  trace->image(gpu,"final",color);
  if(look.clouds)trace->sampledDepth(gpu);
  std::vector<const Image*> inputs;
  sky.auditImages(inputs);
  std::vector<const char*> names={"transmittance","multi","sky_view"};
  if(look.clouds)clouds.auditImages(inputs,look.fullRes,&names);
  for(size_t i=0;i<inputs.size();++i)trace->image(gpu,names[i],inputs[i]->image);
}
void NextGenRuntime::enqueueFiniteReadback() {
  std::vector<const Image*> sources;
  sky.auditImages(sources);
  if (look.clouds) clouds.auditImages(sources,look.fullRes);
  floatReadbacks.resize(sources.size());
  for (size_t i=0;i<sources.size();i++) {
    const auto& image=sources[i]->image;
    const auto& info=image->info();
    auto& part=floatReadbacks[i];part.half=info.format==VK_FORMAT_R16G16B16A16_SFLOAT;
    if (!part.half && info.format!=VK_FORMAT_R32_SFLOAT) throw std::runtime_error("unexpected audit image format");
    auto size=VkDeviceSize(info.extent.width)*info.extent.height*info.extent.depth*(part.half?8:4);
    if (!part.buffer || part.buffer->info().size!=size) {
      DxvkBufferCreateInfo b;b.size=size;b.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
      b.stages=VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_HOST_BIT;
      b.access=VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_HOST_READ_BIT;b.debugName="Cinema finite audit";
      part.buffer=gpu.device->createBuffer(b,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    VkImageSubresourceLayers layer{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    gpu.ctx->copyImageToBuffer(part.buffer,0,0,0,info.format,image,layer,{},info.extent);
  }
}
uint64_t NextGenRuntime::verifyFiniteReadback() const {
  // Called only after the same completed submission as the BeforeUi color copy.
  uint64_t tested=0;
  for (const auto& part:floatReadbacks) {
    auto size=part.buffer->info().size/(part.half?2:4);
    if (part.half) {
      auto data=static_cast<const uint16_t*>(part.buffer->mapPtr(0));
      for (size_t i=0;i<size;i++) if ((data[i]&0x7c00)==0x7c00) throw std::runtime_error("non-finite FP16 cinema image");
    } else {
      auto data=static_cast<const float*>(part.buffer->mapPtr(0));
      for (size_t i=0;i<size;i++) if (!std::isfinite(data[i])) throw std::runtime_error("non-finite FP32 cinema image");
    }
    tested+=size;
  }
  return tested;
}
}
