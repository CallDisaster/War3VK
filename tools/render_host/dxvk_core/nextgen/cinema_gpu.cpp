#include "cinema_gpu.h"
#include <war3_fullscreen_vert.h>

namespace warvk::cinema {
Image CinemaGpu::image(VkExtent3D extent,VkFormat format,VkImageUsageFlags extra,bool stable,uint32_t levels) {
  DxvkImageCreateInfo i; i.type=extent.depth>1?VK_IMAGE_TYPE_3D:VK_IMAGE_TYPE_2D;
  i.extent=extent; i.format=format; i.sampleCount=VK_SAMPLE_COUNT_1_BIT; i.numLayers=1;i.mipLevels=levels;
  i.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|extra;
  if (extra&VK_IMAGE_USAGE_STORAGE_BIT) i.usage|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  i.stages=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  i.access=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT;
  if (extra&VK_IMAGE_USAGE_STORAGE_BIT) i.access|=VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_TRANSFER_READ_BIT;
  if (extra&VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) i.access|=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
  if(extra&VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)i.access|=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  if(extra&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)i.access|=VK_ACCESS_TRANSFER_READ_BIT;
  i.layout=VK_IMAGE_LAYOUT_GENERAL; i.debugName="WarVK cinema image";
  Image out; out.image=device->createImage(i,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if(stable){
    DxvkImageUsageInfo usage; usage.stableGpuAddress=VK_TRUE;
    if(!ctx->ensureImageCompatibility(out.image,usage)) throw std::runtime_error("cannot pin alpha texture");
  }
  auto view=[&](VkImageUsageFlags usage){
    DxvkImageViewKey k; k.format=format; k.usage=usage; k.mipCount=usage==VK_IMAGE_USAGE_SAMPLED_BIT?levels:1; k.layerCount=1; k.layout=i.layout;
    k.viewType=extent.depth>1?VK_IMAGE_VIEW_TYPE_3D:VK_IMAGE_VIEW_TYPE_2D;
    k.aspects=format==VK_FORMAT_D32_SFLOAT?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT;
    return out.image->createView(k);
  };
  out.sampled=view(VK_IMAGE_USAGE_SAMPLED_BIT);
  if (extra&VK_IMAGE_USAGE_STORAGE_BIT) out.storage=view(VK_IMAGE_USAGE_STORAGE_BIT);
  if (extra&VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) out.target=view(VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
  if (extra&VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) out.target=view(VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
  ctx->initImage(out.image,VK_IMAGE_LAYOUT_UNDEFINED); return out;
}
void CinemaGpu::sample(uint32_t slot,const Rc<DxvkImageView>& view) {
  ctx->bindResourceImageView(CinemaStages,64+slot,Rc<DxvkImageView>(view));
}
void CinemaGpu::store(uint32_t slot,const Image& i) { sample(slot,i.storage); }
void CinemaGpu::sampler() {
  if (!linear) {
    DxvkSamplerKey k{}; k.setFilter(VK_FILTER_LINEAR,VK_FILTER_LINEAR,VK_SAMPLER_MIPMAP_MODE_NEAREST);
    k.setAddressModes(VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    linear=device->createSampler(k);
  }
  ctx->bindResourceSampler(CinemaStages,79,Rc<DxvkSampler>(linear));
}
void CinemaGpu::materialSampler() {
  if (!material) {
    DxvkSamplerKey k{}; k.setFilter(VK_FILTER_LINEAR,VK_FILTER_LINEAR,VK_SAMPLER_MIPMAP_MODE_LINEAR);
    k.setAddressModes(VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT,VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT,VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT);
    k.setAniso(8); k.setLodRange(0,15,0);
    material=device->createSampler(k);
  }
  ctx->bindResourceSampler(CinemaStages,79,Rc<DxvkSampler>(material));
}
Rc<DxvkBuffer> CinemaGpu::buffer(const void* data,size_t size,VkBufferUsageFlags usage) {
  DxvkBufferCreateInfo i; i.size=size; i.usage=usage; i.stages=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT;
  i.access=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_HOST_WRITE_BIT; i.debugName="WarVK cinema buffer";
  auto b=device->createBuffer(i,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  std::memcpy(b->mapPtr(0),data,size); return b;
}
void CinemaGpu::uniform(uint32_t slot,const void* data,uint32_t size) {
  auto& b=buffers.at(slot==20?4:slot);
  if (!b || b->info().size!=size) b=buffer(data,size,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
  else {
    auto storage=b->allocateStorage(); std::memcpy(storage->mapPtr(),data,size);
    ctx->invalidateBuffer(b,std::move(storage));
  }
  ctx->bindUniformBuffer(CinemaStages,64+slot,DxvkBufferSlice(b));
}
void CinemaGpu::afterExternalWrites(VkPipelineStageFlags2 stages, VkAccessFlags2 access) {
  auto list=ctx->beginExternalRendering();
  VkMemoryBarrier2 m{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
  m.srcStageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  m.dstStageMask=stages;
  m.srcAccessMask=VK_ACCESS_2_MEMORY_WRITE_BIT;
  m.dstAccessMask=access;
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};dep.memoryBarrierCount=1;dep.pMemoryBarriers=&m;
  device->vkd()->vkCmdPipelineBarrier2(list->getExecCommandBuffer(),&dep);
}
void CinemaGpu::snapshot(Image& dst,const Rc<DxvkImage>& src) {
  // BeforeUi and shadow passes can write these attachments outside this context.
  // beginExternalRendering ends rendering and clears DXVK's access tracker.
  // Publish attachment writes and layout transitions to the snapshot copy.
  afterExternalWrites(VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT);
  auto& i=src->info();
  if (!dst.image || dst.image->info().format!=i.format || dst.image->info().extent.width!=i.extent.width || dst.image->info().extent.height!=i.extent.height)
    dst=image(i.extent,i.format,traceSnapshots?VK_IMAGE_USAGE_TRANSFER_SRC_BIT:0);
  VkImageSubresourceLayers layer{dst.sampled->info().aspects,0,0,1};
  ctx->copyImage(dst.image,layer,{},src,layer,{},i.extent);
}
void CinemaGpu::target(const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth,bool reverse) {
  DxvkRenderTargets targets{}; targets.color[0].view=color; targets.depth.view=depth; ctx->bindRenderTargets(std::move(targets),0);
  const auto size=color->image()->info().extent;
  DxvkViewport vp{}; vp.viewport={0,0,float(size.width),float(size.height),0,1}; vp.scissor={{0,0},{size.width,size.height}};
  ctx->setViewports(1,&vp);
  ctx->setInputLayout(0,nullptr,0,nullptr);
  ctx->setInputAssemblyState(DxvkInputAssemblyState(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,false));
  DxvkRasterizerState rs{}; rs.setCullMode(VK_CULL_MODE_NONE); rs.setDepthClip(true); rs.setSampleCount(VK_SAMPLE_COUNT_1_BIT);
  ctx->setRasterizerState(rs); ctx->setDepthBias({});
  DxvkMultisampleState ms{}; ms.setSampleMask(0xffff); ctx->setMultisampleState(ms);
  DxvkDepthStencilState ds{}; ds.setDepthTest(bool(depth)); ds.setDepthWrite(bool(depth));
  ds.setDepthCompareOp(reverse?VK_COMPARE_OP_GREATER_OR_EQUAL:VK_COMPARE_OP_LESS_OR_EQUAL); ctx->setDepthStencilState(ds);
  DxvkBlendMode blend{}; blend.setWriteMask(0xf); ctx->setBlendMode(0,blend);
}
void CinemaGpu::fullscreen(const Rc<DxvkShader>& frag,const Rc<DxvkImageView>& out,const DxvkBlendMode* blend) {
  target(out); sampler();
  if (blend) ctx->setBlendMode(0,*blend);
  ctx->bindShader<VK_SHADER_STAGE_VERTEX_BIT>(shaders.get("war3_fullscreen_vert.vert",war3_fullscreen_vert,std::size(war3_fullscreen_vert)));
  ctx->bindShader<VK_SHADER_STAGE_FRAGMENT_BIT>(Rc<DxvkShader>(frag));
  const VkDrawIndirectCommand draw{3,1,0,0}; ctx->draw(1,&draw);
}
void CinemaGpu::dispatch(const Rc<DxvkShader>& shader,VkExtent3D groups) {
  sampler(); ctx->bindShader<VK_SHADER_STAGE_COMPUTE_BIT>(Rc<DxvkShader>(shader)); ctx->dispatch(groups.width,groups.height,groups.depth);
}
}
