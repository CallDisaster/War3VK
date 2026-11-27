#include "direct_query.h"
#include <warvk_rt_audit.h>
#include <warvk_rt_terms.h>
#include <warvk_rt_reconstruct.h>
#include <warvk_rt_reconstruct_terms.h>
#include <warvk_rt_direct.h>
#include <warvk_rt_coverage.h>
#include <warvk_spectral_direct.h>
#include <warvk_spectral_audit.h>
#include <warvk_spectral_coverage.h>
#include <warvk_spectral_terms.h>
namespace warvk::rt::core {
DirectQuery::DirectQuery(dxvk::Rc<TriangleScene> geometry,const DirectTargets& t,dxvk::Rc<GpuUse> images)
:scene(std::move(geometry)),retained(std::move(images)),targets(t){
  auto& d=scene->d;auto* ledger=scene->accounts;auto vk=d.vk;auto dev=vk->device();
  const auto& alphaViews=scene->alphaViews;
  if(alphaViews.empty() || alphaViews.size()>64)throw std::invalid_argument("direct alpha view count");
  lights.init(d,ledger,Kind::materials,sizeof(DirectFrame),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT,false);
  referenceResult.init(d,ledger,Kind::results,16,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
  if(t.exportTerms){
    if(t.audit)throw std::invalid_argument("choose term export or D2 audit");
    auto bytes=VkDeviceSize(t.width)*t.height*64;
    if(bytes>d.maxStorageRange)throw std::invalid_argument("term export exceeds storage range");
    terms.init(d,ledger,Kind::results,bytes,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
    filteredTerms.init(d,ledger,Kind::results,bytes,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
  }
  const VkDescriptorType types[]={VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
    VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
    VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
    VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE};
  std::vector<VkDescriptorSetLayoutBinding> b(targets.audit || t.exportTerms?11:10);
  for(uint32_t i=0;i<b.size();++i)b[i]={i,types[i],i==4?64u:i==5?6u:i==8?4u:1u,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
  if(t.exportTerms)b[10].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  b.push_back({11,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr});
  if(t.exportTerms)b.push_back({12,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr});
  b.push_back({13,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,3,VK_SHADER_STAGE_COMPUTE_BIT,nullptr});
  b.push_back({14,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,6,VK_SHADER_STAGE_COMPUTE_BIT,nullptr});
  VkSamplerCreateInfo sc{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sc.magFilter=sc.minFilter=VK_FILTER_LINEAR;
  sc.addressModeU=sc.addressModeV=sc.addressModeW=VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
  sampler.init(d,ledger,Kind::sampler,vk->vkDestroySampler);
  check(vk->vkCreateSampler(dev,&sc,sampler.allocator(),&sampler.value),"alpha sampler"); sampler.created();
  sc.addressModeU=VK_SAMPLER_ADDRESS_MODE_REPEAT;
  sc.addressModeV=sc.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sc.mipmapMode=VK_SAMPLER_MIPMAP_MODE_LINEAR;sc.maxLod=VK_LOD_CLAMP_NONE;
  environmentSampler.init(d,ledger,Kind::sampler,vk->vkDestroySampler);
  check(vk->vkCreateSampler(dev,&sc,environmentSampler.allocator(),&environmentSampler.value),"environment sampler");
  environmentSampler.created();
  VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  sl.bindingCount=b.size(); sl.pBindings=b.data(); layout.init(d,ledger,Kind::descriptorLayout,vk->vkDestroyDescriptorSetLayout);
  check(vk->vkCreateDescriptorSetLayout(dev,&sl,layout.allocator(),&layout.value),"direct descriptor layout"); layout.created();

  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  VkPushConstantRange region{VK_SHADER_STAGE_COMPUTE_BIT,0,4};
  pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&region;
  pl.setLayoutCount=1; pl.pSetLayouts=&layout.value;
  pipeLayout.init(d,ledger,Kind::pipelineLayout,vk->vkDestroyPipelineLayout);
  check(vk->vkCreatePipelineLayout(dev,&pl,pipeLayout.allocator(),&pipeLayout.value),"direct layout"); pipeLayout.created();
  VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  auto discShader=[&](const auto& stock,const auto& physical){
    sm.pCode=t.beamCarriesHorizon?physical:stock;
    sm.codeSize=t.beamCarriesHorizon?sizeof(physical):sizeof(stock);
  };
  if(t.exportTerms)discShader(warvk_rt_terms,warvk_spectral_terms);
  else if(t.parallelCoverage)discShader(warvk_rt_coverage,warvk_spectral_coverage);
  else if(t.audit)discShader(warvk_rt_audit,warvk_spectral_audit);
  else discShader(warvk_rt_direct,warvk_spectral_direct);
  shader.init(d,ledger,Kind::shader,vk->vkDestroyShaderModule);
  check(vk->vkCreateShaderModule(dev,&sm,shader.allocator(),&shader.value),"direct shader"); shader.created();
  if(shader.counts)shader.counts->logical+=sm.codeSize;
  VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cp.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
  cp.stage.module=shader.value;cp.stage.pName="main";cp.layout=pipeLayout.value;
  pipe.init(d,ledger,Kind::pipeline,vk->vkDestroyPipeline);
  check(vk->vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&cp,pipe.allocator(),&pipe.value),"direct pipeline");pipe.created();
  Object<VkShaderModule> fs;
  fs.init(d,ledger,Kind::shader,vk->vkDestroyShaderModule);
  sm.codeSize=t.exportTerms?sizeof(warvk_rt_reconstruct_terms):sizeof(warvk_rt_reconstruct);
  sm.pCode=t.exportTerms?warvk_rt_reconstruct_terms:warvk_rt_reconstruct;
  check(vk->vkCreateShaderModule(dev,&sm,fs.allocator(),&fs.value),"reconstruction shader");
  fs.created();if(fs.counts)fs.counts->logical+=sm.codeSize;
  cp.stage.module=fs.value;
  filter.init(d,ledger,Kind::pipeline,vk->vkDestroyPipeline);
  check(vk->vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&cp,filter.allocator(),&filter.value),"pixel reconstruction");
  filter.created();
  VkDescriptorPoolSize sizes[]={{types[0],1},{types[1],t.exportTerms?6u:4u},{types[4],68},{types[5],12},{types[6],targets.audit?6u:5u},{types[7],1}};
  VkDescriptorPoolCreateInfo po{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  po.maxSets=1;po.poolSizeCount=std::size(sizes);po.pPoolSizes=sizes;
  pool.init(d,ledger,Kind::descriptorPool,vk->vkDestroyDescriptorPool);
  check(vk->vkCreateDescriptorPool(dev,&po,pool.allocator(),&pool.value),"direct descriptors");pool.created();
  VkDescriptorSetAllocateInfo sa{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  sa.descriptorPool=pool.value;sa.descriptorSetCount=1;sa.pSetLayouts=&layout.value;
  check(vk->vkAllocateDescriptorSets(dev,&sa,&set),"direct set");if(ledger)++ledger->byKind[size_t(Kind::descriptorSet)].created;
  VkWriteDescriptorSetAccelerationStructureKHR as{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
  as.accelerationStructureCount=1;as.pAccelerationStructures=&scene->top.handle.value;
  VkDescriptorImageInfo alpha[64]{},surface[6]{},output{VK_NULL_HANDLE,t.output,VK_IMAGE_LAYOUT_GENERAL},audit{VK_NULL_HANDLE,t.audit,VK_IMAGE_LAYOUT_GENERAL};
  VkDescriptorImageInfo sky[4]={{sampler.value,t.transmittance,VK_IMAGE_LAYOUT_GENERAL},{sampler.value,t.cloudDisc,VK_IMAGE_LAYOUT_GENERAL},
    {environmentSampler.value,t.environment,VK_IMAGE_LAYOUT_GENERAL},{sampler.value,t.importance,VK_IMAGE_LAYOUT_GENERAL}};
  VkDescriptorImageInfo incoming[3]={{VK_NULL_HANDLE,t.irradiance[0],VK_IMAGE_LAYOUT_GENERAL},
    {VK_NULL_HANDLE,t.irradiance[1],VK_IMAGE_LAYOUT_GENERAL},{VK_NULL_HANDLE,t.irradiance[2],VK_IMAGE_LAYOUT_GENERAL}};
  VkDescriptorImageInfo coverage[6]{};
  for(size_t i=0;i<6;++i)coverage[i]={VK_NULL_HANDLE,t.coverage[i],VK_IMAGE_LAYOUT_GENERAL};
  VkDescriptorBufferInfo ref{referenceResult.buffer.value,0,16};
  VkDescriptorImageInfo filtered{VK_NULL_HANDLE,t.filtered,VK_IMAGE_LAYOUT_GENERAL};
  VkDescriptorBufferInfo filteredInfo{filteredTerms.buffer.value,0,VK_WHOLE_SIZE};
  VkDescriptorBufferInfo termInfo{terms.buffer.value,0,VK_WHOLE_SIZE};
  for(size_t i=0;i<64;++i)alpha[i]={sampler.value,alphaViews[i<alphaViews.size()?i:0],VK_IMAGE_LAYOUT_GENERAL};
  for(size_t i=0;i<6;++i)surface[i]={VK_NULL_HANDLE,t.surface[i],VK_IMAGE_LAYOUT_GENERAL};
  VkDescriptorBufferInfo buffers[]={{scene->vertices.buffer.value,0,VK_WHOLE_SIZE},{scene->indices.buffer.value,0,VK_WHOLE_SIZE},
    {scene->materials.buffer.value,0,VK_WHOLE_SIZE},{lights.buffer.value,0,sizeof(DirectFrame)}};
  std::vector<VkWriteDescriptorSet> writes(b.size());
  for(uint32_t i=0;i<writes.size();++i){
    auto& w=writes[i];w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;w.dstSet=set;w.dstBinding=b[i].binding;
    w.descriptorCount=b[i].descriptorCount;w.descriptorType=b[i].descriptorType;
    if(w.dstBinding==14)w.pImageInfo=coverage;
    else if(w.dstBinding==13)w.pImageInfo=incoming;
    else if(w.dstBinding==11)w.pImageInfo=&filtered;
    else if(w.dstBinding==12)w.pBufferInfo=&filteredInfo;
    else if(i==10 && t.exportTerms)w.pBufferInfo=&termInfo;
    else if(i==9)w.pBufferInfo=&ref;
    else if(i==8)w.pImageInfo=sky;
    else if(i==0)w.pNext=&as;
    else if(i<=3 || i==7)w.pBufferInfo=buffers+(i==7?3:i-1);
    else w.pImageInfo=i==4?alpha:i==5?surface:i==6?&output:&audit;
  }
  vk->vkUpdateDescriptorSets(dev,writes.size(),writes.data(),0,nullptr);
}
DirectQuery::~DirectQuery(){if(set && scene->accounts)++scene->accounts->byKind[size_t(Kind::descriptorSet)].destroyed;}
std::array<float,4> DirectQuery::referenceAfterCapture() const {
  std::array<float,4> value;
  std::memcpy(value.data(),referenceResult.mapped,sizeof(value));
  return value;
}
void DirectQuery::record(Recording& rec,const DirectFrame& f){
  auto& d=scene->d;auto cmd=rec.begin(this);
  constexpr auto all=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  constexpr auto rw=VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT;
  sceneBarrier(d,cmd,all,rw,all,rw);
  d.vk->vkCmdUpdateBuffer(cmd,lights.buffer.value,0,sizeof(f),&f);
  sceneBarrier(d,cmd,VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,
    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_UNIFORM_READ_BIT);
  d.vk->vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipe.value);
  d.vk->vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeLayout.value,0,1,&set,0,nullptr);
  // Split dense quadrature into bounded dispatches; no readback or temporal history.
  uint32_t rows=f.integrator[0]>=1024?8:targets.height;
  for(uint32_t y=0;y<targets.height;y+=rows){
    d.vk->vkCmdPushConstants(cmd,pipeLayout.value,VK_SHADER_STAGE_COMPUTE_BIT,0,4,&y);
    uint32_t tile=targets.parallelCoverage?4:8;
    rec.dispatch((targets.width+tile-1)/tile,(std::min(rows,targets.height-y)+tile-1)/tile);
  }
  useFilter=f.scales[2]>0;
  if(useFilter){
    sceneBarrier(d,cmd,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
      VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_READ_BIT|VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    d.vk->vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,filter.value);
    rec.dispatch((targets.width+7)/8,(targets.height+7)/8);
  }
  sceneBarrier(d,cmd,all,rw,all,rw);
  if(f.reference[3]>0 || targets.exportTerms)
    sceneBarrier(d,cmd,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
      VK_PIPELINE_STAGE_2_HOST_BIT,VK_ACCESS_2_HOST_READ_BIT);
  rec.restore();
}
}
