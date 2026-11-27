#include "gltf_scene_pass.h"
#include "../rt/film_timers.h"
#include "../../../../src/d3d9/war3/effects/war3_shadow_scene_input.h"
#include <war3_gltf_pbr_vert.h>
#include <war3_gltf_pbr_frag.h>
#include <warvk_spectral_raster.h>
#include <warvk_catalog_raster.h>
#include <warvk_catalog_surface.h>
#include <warvk_spectral_surface.h>
#include <warvk_rt_surface.h>
#include <warvk_rt_transport_surface.h>
#include <warvk_rt_surface_witness.h>
#include <war3_gltf_shadow_vert.h>
#include <war3_gltf_shadow_frag.h>
#include <algorithm>
#include <numeric>

namespace warvk::cinema {
namespace {
// With `mips` the texture gets a full chain: a tiled ground or a rock seen from far off
// shimmers without one. A cut-out texture stays at one level, since its holes close as
// the alpha averages out and distant leaves would vanish.
Rc<DxvkImageView> texture(CinemaGpu& gpu,const Pixels& px,bool mips=false,bool stable=false) {
  auto buffer=gpu.buffer(px.bgra.data(),px.bgra.size(),VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
  const auto levels = textureLevels(px.width, px.height, mips);
  if (levels == 1) {
    auto image=gpu.image({px.width,px.height,1},VK_FORMAT_B8G8R8A8_UNORM,0,stable);
    gpu.ctx->copyBufferToImage(image.image,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{},{px.width,px.height,1},buffer,0,0,0,VK_FORMAT_B8G8R8A8_UNORM);
    return image.sampled;
  }
  DxvkImageCreateInfo i; i.type=VK_IMAGE_TYPE_2D; i.extent={px.width,px.height,1}; i.format=VK_FORMAT_B8G8R8A8_UNORM;
  i.sampleCount=VK_SAMPLE_COUNT_1_BIT; i.numLayers=1; i.mipLevels=levels;
  i.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
  i.stages=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  i.access=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_TRANSFER_READ_BIT
          |VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
  i.layout=VK_IMAGE_LAYOUT_GENERAL; i.debugName="WarVK cinema texture";
  auto image=gpu.device->createImage(i,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if(stable){
    DxvkImageUsageInfo usage; usage.stableGpuAddress=VK_TRUE;
    if(!gpu.ctx->ensureImageCompatibility(image,usage)) throw std::runtime_error("cannot pin alpha texture");
  }
  DxvkImageViewKey k; k.format=i.format; k.usage=VK_IMAGE_USAGE_SAMPLED_BIT; k.mipCount=levels; k.layerCount=1; k.layout=i.layout;
  k.viewType=VK_IMAGE_VIEW_TYPE_2D; k.aspects=VK_IMAGE_ASPECT_COLOR_BIT;
  auto view=image->createView(k);
  gpu.ctx->initImage(image,VK_IMAGE_LAYOUT_UNDEFINED);
  gpu.ctx->copyBufferToImage(image,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{},{px.width,px.height,1},buffer,0,0,0,VK_FORMAT_B8G8R8A8_UNORM);
  gpu.ctx->generateMipmaps(view,VK_FILTER_LINEAR);
  return view;
}
struct alignas(16) MaterialUniform {
  Vector4 base,emissive,surface,alpha,subsurface;
  Vector4 lightPosition[8],lightColor[8];
};
static_assert(sizeof(MaterialUniform)==21*16);
}
void GltfScenePass::upload(CinemaGpu& gpu) {
  if(!pending) return;
  std::vector<Batch> staged;
  if(experiment) experiment->reset();
  if(direct) direct->reset();
  if(!pending->empty()){
    const bool pin=direct || (experiment && experiment->traces());
    auto white=texture(gpu,{1,1,{255,255,255,255}},false,pin), flat=texture(gpu,{1,1,{255,128,128,255}});
    for(auto& a:*pending) {
      std::vector<Rc<DxvkImageView>> images;
      const auto cutout = cutoutImages(a.model);
      std::vector<bool> hitImages;
      if(direct && a.directSurface){
        hitImages.resize(cutout.size());
        for(const auto& prim:a.model.primitives){
          int image=prim.material.textures[0];if(image>=0)hitImages.at(image)=true;
        }
      }
      for(size_t n=0;n<a.model.images.size();n++) images.push_back(texture(gpu,a.model.images[n],!cutout[n],pin && (cutout[n] || (!hitImages.empty() && hitImages[n]))));
      for(size_t p=0;p<a.model.primitives.size();p++) {
        const auto& prim=a.model.primitives[p]; Batch b; b.material=prim.material;
        b.castShadow=a.castShadow && b.material.alpha!=Material::Blend;
        b.subsurface=a.subsurfaceColor;b.subsurface.w=a.subsurfaceStrength;b.material.normalScale*=a.normalStrength;
        b.vertices=prim.vertices.size();b.indices=prim.indices.size();
        for(unsigned t=0;t<5;t++) b.textures[t]=b.material.textures[t]>=0?images.at(b.material.textures[t]):t==1?flat:white;
        b.vb=gpu.buffer(prim.vertices.data(),prim.vertices.size()*sizeof(Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        b.ib=gpu.buffer(prim.indices.data(),prim.indices.size()*4,VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        if(cameraCull) b.bounds=DrawBounds::from(prim);
        if(experiment && experiment->traces()){
          auto tex=b.material.textures[0];
          bool masked=b.material.alpha==Material::Mask;
          b.rayMesh=experiment->primitive(prim,masked && tex>=0?&a.model.images.at(tex):nullptr,masked?b.textures[0]:white);
        }
        if(direct && a.directSurface && b.material.alpha!=Material::Blend){
          int tex=b.material.textures[0];bool mask=b.material.alpha==Material::Mask;
          b.directMesh=direct->primitive(prim,mask && tex>=0?&a.model.images.at(tex):nullptr,b.textures[0]);
        }
        for(bool mirrored:{false,true}) {
          Batch group=b;group.mirrored=mirrored;
          for(auto& node:a.model.parts) if(node.primitive==p)for(auto placement:a.placements) {
            placement.model=placement.model*node.transform;
            if((determinant(placement.model)<0)==mirrored) group.placements.push_back(placement);
          }
          if(!group.placements.empty()){
            group.posed=group.placements;
            group.instances=gpu.buffer(group.posed.data(),group.posed.size()*sizeof(Instance),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            staged.push_back(std::move(group));
          }
        }
      }
    }
  }
  batches=std::move(staged);pending.reset();lastShadowMap=0;observedRefusal=false;
  std::fprintf(stderr,"Cinema glTF scene: %zu primitive batches\n",batches.size());
}
void GltfScenePass::renderOpaque(CinemaGpu& gpu,const Look& look,const SkyAtmospherePass& sky,const scene::PointLights& lights,
    const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth,rt::FilmTimers* timers) {
  if (timers) recordOpaque<true>(gpu,look,sky,lights,color,depth,timers);
  else recordOpaque<false>(gpu,look,sky,lights,color,depth,nullptr);
}

template<bool Measured>
void GltfScenePass::recordOpaque(CinemaGpu& gpu,const Look& look,const SkyAtmospherePass& sky,const scene::PointLights& lights,
    const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth,rt::FilmTimers* timers) {
  if (Measured && pending) {
    timers->start(rt::Pass::Upload);
    upload(gpu);
    timers->stop(rt::Pass::Upload);
  } else upload(gpu);
  if(batches.empty())return;
  auto& u=look.u;auto& ctx=gpu.ctx;
  if constexpr (Measured) timers->camera(u.viewProj.data);
  gpu.target(color,depth,u.depthRange.w<0);gpu.materialSampler();
  gpu.sample(4,sky.transmittanceLutView());gpu.sample(6,sky.skyViewLutView());
  if(look.catalog)gpu.sample(14,sky.diffuseSkyView());
  DxvkViewport vp{};vp.viewport={u.viewport.x+.5f,u.viewport.y+u.viewport.w+.5f,u.viewport.z,-u.viewport.w,u.depthRange.x,u.depthRange.x+1/u.depthRange.y};
  vp.scissor={{int32_t(u.viewport.x),int32_t(u.viewport.y)},{uint32_t(u.viewport.z),uint32_t(u.viewport.w)}};ctx->setViewports(1,&vp);
  DxvkVertexInput attrs[10];const VkFormat f4=VK_FORMAT_R32G32B32A32_SFLOAT,f3=VK_FORMAT_R32G32B32_SFLOAT;
  const VkFormat formats[]={f3,f3,f4,VK_FORMAT_R32G32_SFLOAT,f4};const uint32_t offsets[]={0,12,24,40,48};
  for(uint32_t i=0;i<10;i++)attrs[i]=DxvkVertexInput(DxvkVertexAttribute{i,i<5?0u:1u,i<5?formats[i]:f4,i<5?offsets[i]:(i-5)*16});
  DxvkVertexInput binds[]={DxvkVertexInput(DxvkVertexBinding{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX,0}),
                           DxvkVertexInput(DxvkVertexBinding{1,sizeof(Instance),VK_VERTEX_INPUT_RATE_INSTANCE,1})};
  ctx->setInputLayout(10,attrs,2,binds);
  std::vector<size_t> order(batches.size());std::iota(order.begin(),order.end(),0);
  auto dist=[&](const Instance& inst){auto d=inst.model[3]-u.eyeTime;return d.x*d.x+d.y*d.y+d.z*d.z;};
  if(experiment) experiment->poses.clear();
  if(direct) direct->poses.clear();
  for(auto& b:batches) {
    bool moving=false;
    for(size_t i=0;i<b.placements.size();i++){
      auto instance=b.placements[i]; auto& m=instance.model;
      // A coherent affine sway for the entire instance. CSM consumes this same matrix.
      m[2].x+=.012f*instance.tintAndWind.w*std::sin(u.eyeTime.w*1.4f+m[3].x*.01f);
      moving|=instance.tintAndWind.w!=0;b.posed[i]=instance;
    }
    if(b.material.alpha==Material::Blend)std::stable_sort(b.posed.begin(),b.posed.end(),[&](auto& a,auto& c){return dist(a)>dist(c);});
    if(experiment && experiment->traces()) for(auto& instance:b.posed) experiment->instance(b.rayMesh,instance.model);
    if(direct && b.directMesh!=UINT32_MAX) for(const auto& instance:b.posed)direct->instance(b.directMesh,instance.model,instance.tintAndWind);
    if(moving || b.material.alpha==Material::Blend){
      auto storage=b.instances->allocateStorage();std::memcpy(storage->mapPtr(),b.posed.data(),b.posed.size()*sizeof(Instance));
      ctx->invalidateBuffer(b.instances,std::move(storage));
    }
    if(cameraCull){
      std::vector<Instance> visible;
      visible.swap(b.visibleScratch);
      visible.clear();
      visible.reserve(b.posed.size());
      for(const auto& instance:b.posed)
        if(b.bounds.visible(u.viewProj*instance.model)) visible.push_back(instance);
      b.visibleCount=uint32_t(visible.size());
      if(!visible.empty() && visible.size()<b.posed.size()){
        if(!b.visibleBuffer){
          DxvkBufferCreateInfo info;
          info.size=b.posed.size()*sizeof(Instance);
          info.usage=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
          info.stages=VK_PIPELINE_STAGE_VERTEX_INPUT_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT;
          info.access=VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT;
          info.debugName="Cinema visible instances";
          b.visibleBuffer=gpu.device->createBuffer(info,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        }
        auto bytes=visible.size()*sizeof(Instance);
        auto data=reinterpret_cast<const uint8_t*>(visible.data());
        for(size_t offset=0;offset<bytes;offset+=65536)
          ctx->updateBuffer(b.visibleBuffer,offset,std::min<size_t>(65536,bytes-offset),data+offset);
      }
      visible.swap(b.visibleScratch);
    }
  }
  std::stable_sort(order.begin(),order.end(),[&](size_t i,size_t j){
    bool a=batches[i].material.alpha==Material::Blend,b=batches[j].material.alpha==Material::Blend;
    return a!=b?!a:a&&dist(batches[i].posed.front())>dist(batches[j].posed.front());
  });
  MaterialUniform m{};
  std::vector<size_t> nearest(lights.count);std::iota(nearest.begin(),nearest.end(),0);
  auto lightDistance=[&](size_t i){auto& p=lights.lights[i].position;return std::pow(p[0]-u.eyeTime.x,2)+std::pow(p[1]-u.eyeTime.y,2)+std::pow(p[2]-u.eyeTime.z,2);};
  std::stable_sort(nearest.begin(),nearest.end(),[&](size_t a,size_t b){return lightDistance(a)<lightDistance(b);});
  auto count=std::min<size_t>(8,nearest.size());
  for(size_t i=0;i<count;i++){auto& l=lights.lights[nearest[i]];m.lightPosition[i]={l.position[0],l.position[1],l.position[2],l.range};m.lightColor[i]={l.color[0],l.color[1],l.color[2],l.intensity};}
  auto raster=[&](bool coveragePass){
    if(coveragePass){
      direct->coverageTargets(gpu,depth);
      auto large=vp;
      large.viewport.x*=2;large.viewport.y*=2;large.viewport.width*=2;large.viewport.height*=2;
      large.scissor.offset.x*=2;large.scissor.offset.y*=2;large.scissor.extent.width*=2;large.scissor.extent.height*=2;
      ctx->setViewports(1,&large);
    }else if(direct){
      direct->targets(gpu,color,depth);
      ctx->setViewports(1,&vp);
    }
    for(auto i:order){
      auto& b=batches[i];auto& mat=b.material;
      if constexpr (Measured) if(!coveragePass)timers->pose(i,b.posed.data(),b.posed.size()*sizeof(Instance));
      m.base=mat.base;m.emissive=mat.emissive;m.surface={mat.metallic,mat.roughness,mat.normalScale,mat.occlusion};
      if(direct)m.emissive.w=b.directMesh!=UINT32_MAX?float(i+1):0.f;
      m.alpha={mat.cutoff,float(mat.alpha),float(mat.doubleSided),float(count)};m.subsurface=b.subsurface;gpu.uniform(1,&m,sizeof(m));
      for(int t=0;t<5;t++)gpu.sample(9+t,b.textures[t]);
      DxvkRasterizerState rs{};rs.setDepthClip(true);rs.setSampleCount(VK_SAMPLE_COUNT_1_BIT);
      const bool clockwise=b.mirrored != (u.altitude.w>0);
      rs.setFrontFace(clockwise?VK_FRONT_FACE_CLOCKWISE:VK_FRONT_FACE_COUNTER_CLOCKWISE);
      rs.setCullMode(mat.doubleSided?VK_CULL_MODE_NONE:VK_CULL_MODE_BACK_BIT);
      ctx->setRasterizerState(rs);
      DxvkBufferSlice rasterInstances(b.instances);
      uint32_t visibleCount=uint32_t(b.posed.size());
      if(cameraCull){
        visibleCount=b.visibleCount;
        if(!visibleCount) continue;
        if(visibleCount!=b.posed.size()) rasterInstances=DxvkBufferSlice(b.visibleBuffer);
      }
      ctx->bindVertexBuffer(0,DxvkBufferSlice(b.vb),sizeof(Vertex));ctx->bindVertexBuffer(1,std::move(rasterInstances),sizeof(Instance));
      ctx->bindIndexBuffer(DxvkBufferSlice(b.ib),VK_INDEX_TYPE_UINT32);
      const VkDrawIndexedIndirectCommand draw{b.indices,visibleCount,0,0,0};
      DxvkDepthStencilState ds{};ds.setDepthTest(true);ds.setDepthWrite(mat.alpha!=Material::Blend);
      ds.setDepthCompareOp(u.depthRange.w>0?VK_COMPARE_OP_LESS_OR_EQUAL:VK_COMPARE_OP_GREATER_OR_EQUAL);ctx->setDepthStencilState(ds);
      DxvkBlendMode blend{};
      if(mat.alpha==Material::Mask) {
        if constexpr (Measured) timers->start(rt::Pass::Mask);
        ctx->setBlendMode(0,blend);
        if(direct)for(unsigned i=1;i<=6;++i)ctx->setBlendMode(i,blend);
        ctx->bindShader<VK_SHADER_STAGE_VERTEX_BIT>(gpu.shaders.get("war3_gltf_shadow.vert",war3_gltf_shadow_vert,std::size(war3_gltf_shadow_vert)));
        ctx->bindShader<VK_SHADER_STAGE_FRAGMENT_BIT>(gpu.shaders.get("war3_gltf_shadow.frag",war3_gltf_shadow_frag,std::size(war3_gltf_shadow_frag)));
        ctx->drawIndexed(1,&draw);
        if constexpr (Measured) { timers->stop(rt::Pass::Mask); timers->draw(draw.instanceCount,draw.indexCount,true); }
      }
      if constexpr (Measured) timers->start(rt::Pass::Raster);
      blend.setWriteMask(15);blend.setBlendEnable(mat.alpha==Material::Blend);
      blend.setColorOp(VK_BLEND_FACTOR_SRC_ALPHA,VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,VK_BLEND_OP_ADD);
      blend.setAlphaOp(VK_BLEND_FACTOR_ONE,VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,VK_BLEND_OP_ADD);ctx->setBlendMode(0,blend);
      ctx->bindShader<VK_SHADER_STAGE_VERTEX_BIT>(gpu.shaders.get("war3_gltf_pbr.vert",war3_gltf_pbr_vert,std::size(war3_gltf_pbr_vert)));
      if(direct){
        DxvkBlendMode write{};write.setWriteMask(15);
        for(unsigned i=1;i<=6;++i)ctx->setBlendMode(i,write);
        if(direct->fillWitness){
          ctx->setBlendMode(7,write);
          ctx->bindShader<VK_SHADER_STAGE_FRAGMENT_BIT>(gpu.shaders.get("warvk_rt_surface_witness.frag",warvk_rt_surface_witness,std::size(warvk_rt_surface_witness)));
        }else if(look.catalog && look.term!=8 && look.term!=11){
          ctx->bindShader<VK_SHADER_STAGE_FRAGMENT_BIT>(gpu.shaders.get("warvk_catalog_surface.frag",warvk_catalog_surface,std::size(warvk_catalog_surface)));
        }else if(look.spectral && look.term!=8 && look.term!=11){
          ctx->bindShader<VK_SHADER_STAGE_FRAGMENT_BIT>(gpu.shaders.get("warvk_spectral_surface.frag",warvk_spectral_surface,std::size(warvk_spectral_surface)));
        }else if(look.term!=8 && look.term!=11){
          ctx->bindShader<VK_SHADER_STAGE_FRAGMENT_BIT>(gpu.shaders.get("warvk_rt_transport_surface.frag",warvk_rt_transport_surface,std::size(warvk_rt_transport_surface)));
        }else ctx->bindShader<VK_SHADER_STAGE_FRAGMENT_BIT>(gpu.shaders.get("warvk_rt_surface.frag",warvk_rt_surface,std::size(warvk_rt_surface)));
      } else if(look.catalog)ctx->bindShader<VK_SHADER_STAGE_FRAGMENT_BIT>(gpu.shaders.get("warvk_catalog_raster.frag",warvk_catalog_raster,std::size(warvk_catalog_raster)));
      else if(look.spectral)ctx->bindShader<VK_SHADER_STAGE_FRAGMENT_BIT>(gpu.shaders.get("warvk_spectral_raster.frag",warvk_spectral_raster,std::size(warvk_spectral_raster)));
      else ctx->bindShader<VK_SHADER_STAGE_FRAGMENT_BIT>(gpu.shaders.get("war3_gltf_pbr.frag",war3_gltf_pbr_frag,std::size(war3_gltf_pbr_frag)));
      ctx->drawIndexed(1,&draw);
      if constexpr (Measured) { timers->stop(rt::Pass::Raster); timers->draw(draw.instanceCount,draw.indexCount,false); }
    }
  };
  if(direct && direct->coverageEnabled(look))raster(true);
  raster(false);
}
void GltfScenePass::renderShadowCasters(War3FrameScene& target,dxvk::war3::effects::ShadowCasterPool& pool,uint64_t frame,uint64_t map,uint64_t device,rt::FilmTimers* timers) {
  namespace fx=dxvk::war3::effects;
  // The native CSM executor owns the cascade matrices, depth attachments and reuse policy.
  // Feed it the same immutable streams the forward draw bound, before sealing this frame.
  fx::ShadowCasterAccount local;
  uint32_t masked=0;
  for(auto& b:batches) if(b.castShadow){
    fx::ShadowCasterGeometry g;g.vertexBuffer=b.vb;g.stride=sizeof(Vertex);g.positionFloat3=true;
    g.triangleList=true;g.indexBuffer=b.ib;g.indexType=VK_INDEX_TYPE_UINT32;g.numVertices=b.vertices;g.primitiveCount=b.indices/3;
    g.alphaTest=b.material.alpha==Material::Mask;g.alphaRef=b.material.cutoff/std::max(.0001f,b.material.base.w);
    g.alphaTexture=b.textures[0];g.uvOffset=offsetof(Vertex,uv);g.uvFloat2=true;
    for(auto& inst:b.posed){
      scene::ShadowCaster record;std::memcpy(record.world.data(),inst.model.data,64);
      record.flags=scene::ShadowCasterFlag::DepthTest|scene::ShadowCasterFlag::DepthWrite;
      record.category=uint32_t(War3RenderState::StageCategory::WorldObject);record.stage=5;
      auto result=fx::AppendShadowCaster(target,local,pool,record,g,frame,map,device);
      if(result==fx::ShadowCasterRefusal::None) masked+=g.alphaTest;
    }
  }
  if (timers) timers->casters(local.received-local.refused);
  if (lastShadowMap!=map || lastShadowDevice!=device || observedRefusal!=(local.refused!=0)) {
    std::fprintf(stderr,"Cinema CSM frame=%llu accepted=%llu masked=%u refused=%llu\n",
      (unsigned long long)frame,(unsigned long long)(local.received-local.refused),masked,(unsigned long long)local.refused);
    lastShadowMap=map;lastShadowDevice=device;observedRefusal=local.refused!=0;
  }
}
}
