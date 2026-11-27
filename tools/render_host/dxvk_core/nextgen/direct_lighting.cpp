#include "direct_lighting.h"
#include "../rt/ray_dxvk.h"
#include <warvk_rt_restore.h>
#include <warvk_rt_compact.h>
#include <warvk_rt_linear_restore.h>
#include <warvk_rt_fill.h>
#include <warvk_rt_d2_specular.h>
#include <warvk_rt_protect.h>
#include <cmath>
#include <iomanip>
namespace warvk::cinema {
namespace {
struct RetainedImages final : rt::core::GpuUse {std::vector<Rc<DxvkImageView>> refs;};
std::array<float,4> pack(const Vector4& v){return {v.x,v.y,v.z,v.w};}
float half(uint16_t s){
  uint32_t e=(s>>10)&31,m=s&1023;
  float v=e==31?(m?NAN:INFINITY):std::ldexp(float(e?1024+m:m),e?int(e)-25:-24);
  return (s&32768)?-v:v;
}
}
DirectLighting::DirectLighting(const rt::core::RayDevice& d,bool filmMeasured):FilmGeometry(false),device(d),measured(filmMeasured || d.measure){
  gateNormals=_wgetenv(L"WARVK_RT_FILTER_DEPTH_ONLY")==nullptr;
  exportPixels=_wgetenv(L"WARVK_RT_EXPORT")!=nullptr;
  fillWitness=_wgetenv(L"WARVK_RT_FILL_WITNESS")!=nullptr;
  if(auto p=_wgetenv(L"WARVK_RT_DIRECT_AUDIT")) auditDir=p;
  if(auto quality=_wgetenv(L"WARVK_RT_DIRECT_REFERENCE"))
    auditQuality=std::wstring_view(quality)==L"dense"?2:std::wstring_view(quality)==L"sparse"?-1:0;
  if(auto p=_wgetenv(L"WARVK_RT_DIRECT_PIXELS"))dumpPixels=std::wstring_view(p)==L"1";
}
void DirectLighting::reset(){query=nullptr;geometry=nullptr;resetGeometry();}
bool DirectLighting::coverageEnabled(const Look& look) const {
  return look.coverageSamples==4 && look.term<8 && !fillWitness && auditDir.empty();
}
void DirectLighting::coverageTargets(CinemaGpu& gpu,const Rc<DxvkImageView>& depth){
  auto native=depth->image()->info().extent;
  VkExtent3D size{native.width*2,native.height*2,1};
  if(!coverageDepth.image || coverageDepth.image->info().extent.width!=size.width ||
      coverageDepth.image->info().extent.height!=size.height){
    query=nullptr;
    coverageDepth=gpu.image(size,depth->info().format,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    for(size_t i=0;i<coverage.size();++i)
      coverage[i]=gpu.image(size,i?VK_FORMAT_R16G16B16A16_SFLOAT:VK_FORMAT_R32G32B32A32_SFLOAT,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,true);
  }
  VkOffset3D src[2]={{0,0,0},{int32_t(native.width),int32_t(native.height),1}};
  VkOffset3D dst[2]={{0,0,0},{int32_t(size.width),int32_t(size.height),1}};
  gpu.afterExternalWrites();
  gpu.ctx->blitImageView(coverageDepth.target,dst,depth,src,VK_FILTER_NEAREST);
  gpu.ctx->clearRenderTarget(coverage[0].target,VK_IMAGE_ASPECT_COLOR_BIT,VkClearValue{},0);
  DxvkRenderTargets t{};t.depth.view=coverageDepth.target;
  for(size_t i=0;i<coverage.size();++i)t.color[i+1].view=coverage[i].target;
  gpu.ctx->bindRenderTargets(std::move(t),0);
}
void DirectLighting::targets(CinemaGpu& gpu,const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth){
  const auto extent=color->image()->info().extent;
  if(!surface[0].image || surface[0].image->info().extent.width!=extent.width || surface[0].image->info().extent.height!=extent.height){
    query=nullptr;d2Material={};
    for(size_t i=0;i<surface.size();++i)
      surface[i]=gpu.image(extent,i==1?VK_FORMAT_R16G16B16A16_SFLOAT:VK_FORMAT_R32G32B32A32_SFLOAT,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (!i?VK_IMAGE_USAGE_TRANSFER_SRC_BIT:0),true);
    if(fillWitness)rasterWitness=gpu.image(extent,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    computedFill=gpu.image(extent,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT,true);
    filterColour=gpu.image(extent,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT,true);
    bounceIrradiance=gpu.image(extent,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT,true);
    filtered=gpu.image(extent,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT,true);
    result=gpu.image(extent,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT,true);
    if(!auditDir.empty())audit=gpu.image(extent,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT,true);
  }
  gpu.ctx->clearRenderTarget(surface[0].target,VK_IMAGE_ASPECT_COLOR_BIT,VkClearValue{},0);
  DxvkRenderTargets t{};t.color[0].view=color;t.depth.view=depth;
  for(size_t i=0;i<surface.size();++i)t.color[i+1].view=surface[i].target;
  if(fillWitness)t.color[7].view=rasterWitness.target;
  gpu.ctx->bindRenderTargets(std::move(t),0);
}
void DirectLighting::light(CinemaGpu& gpu,const Look& look,const Rc<DxvkImageView>& transmittance,
    const Rc<DxvkImageView>& skyView,const Rc<DxvkImageView>& cloudDisc,const Rc<DxvkImageView>& environment,const Rc<DxvkImageView>& importance,Vector4 reference,rt::FilmTimers* timers){
  if(poses.empty())return;
  displayShoulder=look.shoulder;
  // Restore the camera uniforms after the cloud probe. Use the stock material
  // sampler for D2's level-zero environment lookups.
  bool oldFill=look.term==8 || look.term==11;
  if(oldFill || fillWitness){
    gpu.uniform(0,&look.u,sizeof(look.u));
    gpu.sample(1,surface[0].sampled);gpu.sample(2,surface[3].sampled);
    gpu.sample(3,surface[2].sampled);gpu.sample(4,transmittance);
    gpu.sample(5,surface[4].sampled);gpu.sample(6,skyView);gpu.sample(7,surface[5].sampled);
    gpu.store(8,computedFill);gpu.materialSampler();
    auto shader=look.term==11?gpu.shaders.get("warvk_rt_d2_specular.comp",warvk_rt_d2_specular,std::size(warvk_rt_d2_specular)):
      gpu.shaders.get("warvk_rt_fill.comp",warvk_rt_fill,std::size(warvk_rt_fill));
    gpu.ctx->bindShader<VK_SHADER_STAGE_COMPUTE_BIT>(std::move(shader));
    auto extent=result.image->info().extent;
    gpu.ctx->dispatch((extent.width+7)/8,(extent.height+7)/8,1);
  }
  constexpr std::array<size_t,3> compactSlots{2,3,5};
  if(look.term==8){
    auto shader=gpu.shaders.get("warvk_rt_compact.frag",warvk_rt_compact,std::size(warvk_rt_compact));
    for(size_t i=0;i<compactSlots.size();++i){
      if(!d2Material[i].image)d2Material[i]=gpu.image(result.image->info().extent,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,true);
      gpu.sample(1,surface[compactSlots[i]].sampled);gpu.fullscreen(shader,d2Material[i].target);
    }
  }
  if(timers)timers->start(rt::Pass::DirectScene);
  if(!geometry){
    Rc<RetainedImages> materials=new RetainedImages;materials->refs=views;
    if(timers || measured){
      std::array<uint64_t,2> primitive{},triangles{},placed{},instanced{};
      for(const auto& m:source.meshes){++primitive[m.masked];triangles[m.masked]+=m.indices.size()/3;}
      for(const auto& p:poses){const auto& m=source.meshes.at(p.mesh);++placed[m.masked];instanced[m.masked]+=m.indices.size()/3;}
      for(int mode=0;mode<2;++mode)
        std::fprintf(stderr,"Ray scene %s: %llu primitives, %llu source triangles, %llu placements, %llu placed triangles, %zu base views\n",
          mode?"MASK":"OPAQUE",(unsigned long long)primitive[mode],(unsigned long long)triangles[mode],
          (unsigned long long)placed[mode],(unsigned long long)instanced[mode],views.size());
    }
    geometry=new rt::core::TriangleScene(device,source,uint32_t(poses.size()),true,measured || !auditDir.empty(),materials);
    if(measured || !auditDir.empty())std::fprintf(stderr,"Cinema RT geometry: %zu primitives, %zu instances, %zu alpha views\n",
      source.meshes.size(),poses.size(),geometry->alphaViews.size());
    source={};
  }
  bool multisample=coverageEnabled(look);
  bool parallel=multisample && !look.coverageEdgesOnly && look.coverageCenterWeight==0 &&
                !exportPixels && look.skySamples<1024;
  bool switchLayout=previousComparison!=(look.term==8) || previousCoverage!=multisample ||
                    previousParallel!=parallel;
  previousParallel=parallel;
  previousCoverage=multisample;
  previousComparison=look.term==8;
  if(!query || switchLayout || previousOldFill!=oldFill || previousBeam!=transmittance->handle()){
    previousBeam=transmittance->handle();
    previousOldFill=oldFill;
    auto extent=result.image->info().extent;
    rt::core::DirectTargets t{};t.width=extent.width;t.height=extent.height;t.parallelCoverage=parallel;
    t.beamCarriesHorizon=look.spectral.has_value();
    Rc<RetainedImages> pin=new RetainedImages;
    for(size_t i=0;i<surface.size();++i){t.surface[i]=surface[i].sampled->handle();pin->refs.push_back(surface[i].sampled);}
    if(previousComparison){
      for(size_t i=0;i<compactSlots.size();++i){
        t.surface[compactSlots[i]]=d2Material[i].sampled->handle();pin->refs.push_back(d2Material[i].sampled);
      }
    }
    if(oldFill){t.surface[4]=computedFill.sampled->handle();pin->refs.push_back(computedFill.sampled);}
    for(size_t i=0;i<surface.size();++i){
      const auto& view=multisample?coverage[i].sampled:surface[i].sampled;
      t.coverage[i]=view->handle();pin->refs.push_back(view);
    }
    t.irradiance={computedFill.storage->handle(),bounceIrradiance.storage->handle(),filterColour.storage->handle()};
    pin->refs.push_back(filterColour.storage);
    pin->refs.push_back(computedFill.storage);pin->refs.push_back(bounceIrradiance.storage);
    t.transmittance=transmittance->handle();pin->refs.push_back(transmittance);
    t.importance=importance->handle();pin->refs.push_back(importance);
    t.exportTerms=exportPixels && !fillWitness && auditDir.empty() && look.term!=8;
    t.environment=environment->handle();pin->refs.push_back(environment);
    t.cloudDisc=cloudDisc->handle();pin->refs.push_back(cloudDisc);
    t.filtered=filtered.storage->handle();pin->refs.push_back(filtered.storage);
    t.output=result.storage->handle();pin->refs.push_back(result.storage);
    if(audit.storage){t.audit=audit.storage->handle();pin->refs.push_back(audit.storage);}
    query=new rt::core::DirectQuery(geometry,t,pin);
  }
  rt::core::DirectFrame f{};f.sun=pack(look.u.sun);f.eye=pack(look.u.eyeTime);f.eye[3]=float(auditQuality);
  f.altitude=pack(look.u.altitude);f.altitude[3]=look.clouds?1.f:0.f;
  f.tint=pack(look.u.sunTint);f.reference=pack(reference);f.reference[3]=timers?1.f:0.f;
  f.integrator={float(look.skySamples),float(look.term),look.shoulder,look.ambientFloor};
  reconstruct=look.reconstruction>0 && look.skySamples<1024 && (look.term==0 || look.term==3 || look.term==5);
  f.scales={look.skyScale,look.bounceScale,reconstruct?look.reconstruction:0.f,look.skySpecularScale};
  f.keyTint=pack(look.keyTint);f.fillTint=pack(look.fillTint);
  f.coverageSettings={multisample?4.f:1.f,look.coverageEdgesOnly?1.f:0.f,
                      look.coverageCenterWeight,gateNormals?1.f:0.f};
  if(look.fires)for(size_t i=0;i<f.fires.size();++i){
    auto& a=(*look.fires)[i];auto& b=f.fires[i];b.position=pack(a.positionRadius);b.color=pack(a.colorIntensity);
    double phase=6.28318530718*(look.u.eyeTime.w*a.frequency+a.phase);
    b.color[3]*=1+a.flicker*float(.65*std::sin(phase)+.35*std::sin(phase*1.73));
    b.parameters[0]=a.range;
  }
  rt::DxvkRecording rec(*gpu.ctx);
  geometry->recordFrame(rec,poses);
  if(timers){timers->stop(rt::Pass::DirectScene);timers->start(rt::Pass::DirectRays);}
  query->record(rec,f);
  if(timers)timers->stop(rt::Pass::DirectRays);
  if(measured){
    uint64_t used=0,reserved=0;
    const auto heaps=gpu.device->adapter()->getMemoryHeapInfo();
    for(uint32_t i=0;i<heaps.heapCount;++i)if(heaps.heaps[i].heapFlags&VK_MEMORY_HEAP_DEVICE_LOCAL_BIT){
      const auto alloc=gpu.device->getMemoryStats(i);used+=alloc.memoryUsed;reserved+=alloc.memoryAllocated;
    }
    auto raw=geometry->accounts->liveDeviceBytes();
    peakUsed=std::max(peakUsed,used+raw);peakReserved=std::max(peakReserved,reserved+raw);
  }
}
void DirectLighting::resolve(CinemaGpu& gpu,const Rc<DxvkImageView>& color,rt::FilmTimers* timers){
  if(!ready())return;
  if(timers)timers->start(rt::Pass::DirectRestore);
  auto extent=color->image()->info().extent;
  if(!legacy.image || legacy.image->info().format!=color->info().format || legacy.image->info().extent.width!=extent.width || legacy.image->info().extent.height!=extent.height)
    legacy=gpu.image(extent,color->info().format,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  gpu.snapshot(legacy,color->image());
  gpu.sample(1,surface[0].sampled);gpu.sample(2,lightingImage().sampled);
  if(previousComparison)gpu.fullscreen(gpu.shaders.get("warvk_rt_restore.frag",warvk_rt_restore,std::size(warvk_rt_restore)),color);
  else{
    const auto format=color->info().format;
    const bool hdr=format==VK_FORMAT_R16G16B16A16_SFLOAT || format==VK_FORMAT_R32G32B32A32_SFLOAT;
    Vector4 bridge{hdr?0.f:displayShoulder,0,0,0};gpu.uniform(0,&bridge,sizeof(bridge));
    gpu.fullscreen(gpu.shaders.get("warvk_rt_linear_restore.frag",warvk_rt_linear_restore,std::size(warvk_rt_linear_restore)),color);
  }
  gpu.ctx->beginExternalRendering();
  if(timers)timers->stop(rt::Pass::DirectRestore);
}
void DirectLighting::protect(CinemaGpu& gpu,const Rc<DxvkImageView>& color){
  if(!ready() || !legacy.target)return;
  gpu.afterExternalWrites();
  gpu.sample(1,surface[0].sampled);gpu.sample(2,legacy.sampled);
  gpu.fullscreen(gpu.shaders.get("warvk_rt_protect.frag",warvk_rt_protect,std::size(warvk_rt_protect)),color);
  gpu.ctx->beginExternalRendering();
}
void DirectLighting::writeBudget(const fs::path& folder,double time)const{
  if(!ready() || !measured)return;
  const auto& s=*geometry;
  std::ofstream out(folder/"rt_direct_budget.jsonl",std::ios::app);
  out.exceptions(std::ios::badbit|std::ios::failbit);
  out<<"{\"t\":"<<time<<",\"used_peak\":"<<peakUsed<<",\"reserved_peak\":"<<peakReserved
     <<",\"rt_peak\":"<<s.accounts->peakDeviceBytes()<<",\"rt_live\":"<<s.accounts->liveDeviceBytes()
     <<",\"blas_before\":"<<s.uncompactedBytes<<",\"blas_after\":"<<s.compactedBytes
     <<",\"build_scratch\":"<<s.coldBytes<<",\"update_scratch\":"<<s.updateBytes<<",\"resources\":"<<s.accounts->json()<<"}\n";
}
void DirectLighting::enqueueAudit(CinemaGpu& gpu){
  if(!ready() || !audit.image)return;
  const auto extent=audit.image->info().extent;
  auto bytes=uint64_t(extent.width)*extent.height*8;
  if(!readback || readback->info().size!=bytes+16){
    DxvkBufferCreateInfo b;b.size=bytes+16;b.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    b.stages=VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_HOST_BIT;b.access=VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_HOST_READ_BIT;
    readback=gpu.device->createBuffer(b,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  }
  gpu.afterExternalWrites();
  VkImageSubresourceLayers layer{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  gpu.ctx->copyImageToBuffer(readback,0,0,0,VK_FORMAT_R16G16B16A16_SFLOAT,audit.image,layer,{},extent);
  gpu.ctx->copyImageToBuffer(readback,bytes,0,0,VK_FORMAT_R32G32B32A32_SFLOAT,surface[0].image,layer,
    {int32_t(extent.width*.42),int32_t(extent.height*.76),0},{1,1,1});
}
void DirectLighting::finishAudit(double time){
  if(!ready() || !readback)return;
  auto extent=audit.image->info().extent;auto n=size_t(extent.width)*extent.height;
  auto p=static_cast<const uint16_t*>(readback->mapPtr(0));
  std::vector<uint16_t> exported;
  if(dumpPixels)exported.assign(p,p+4*n);
  size_t count=0,firePixels=0;double sun=0,fire=0;
  uint64_t sunRays=0,fireRays=0;
  for(size_t i=0;i<n;++i){
    const auto bits=p[4*i+3];
    if(dumpPixels)exported[4*i+3]=bits?0x3c00:0xbc00;
    if(!bits)continue;
    uint32_t code=(bits&0x7fff)-1024+((bits&0x8000)?30720:0);
    sunRays+=code/257;fireRays+=code%257;
    ++count;sun+=half(p[4*i]);fire+=half(p[4*i+2]);firePixels+=p[4*i+2]!=0;
  }
  if(dumpPixels){
    std::ofstream raw(auditDir/("terms_"+std::to_string(std::llround(time*1000000))+".rgba16f"),std::ios::binary);
    raw.exceptions(std::ios::failbit|std::ios::badbit);raw.write(reinterpret_cast<const char*>(exported.data()),n*8);
  }
  auto pos=reinterpret_cast<const float*>(p+4*n);auto& scene=*geometry;
  std::ofstream out(auditDir/"direct.jsonl",std::ios::app);out.exceptions(std::ios::badbit|std::ios::failbit);
  out<<std::setprecision(12)<<"{\"t\":"<<time<<",\"owned\":"<<count<<",\"sun_mean\":"<<sun/std::max<size_t>(1,count)
    <<",\"sun_rays\":"<<sunRays<<",\"fire_rays\":"<<fireRays<<",\"fire_mean\":"<<fire/std::max<size_t>(1,count)<<",\"fire_pixels\":"<<firePixels<<",\"probe_xyz_owner\":["<<pos[0]<<','<<pos[1]<<','<<pos[2]<<','<<pos[3]
    <<"],\"blas_before\":"<<scene.uncompactedBytes<<",\"blas_after\":"<<scene.compactedBytes<<",\"rt_peak\":"<<scene.accounts->peakDeviceBytes()
    <<",\"rt_live\":"<<scene.accounts->liveDeviceBytes()<<"}\n";
}
}
