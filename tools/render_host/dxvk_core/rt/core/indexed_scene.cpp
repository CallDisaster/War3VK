#include "indexed_scene.h"
#include "triangle_scene.h"
#include <warvk_rt_sun.h>
#include <chrono>

namespace warvk::rt::core {
namespace {
static_assert(sizeof(SunFrame)==120);
class Query;
struct Pending final : GpuUse {
  dxvk::Rc<Query> owner;
  explicit Pending(Query* q);
  ~Pending();
};
class Query final : public IndexedQuery {
public:
  Query(const RayDevice&,const IndexedSet&,uint32_t,uint32_t,uint32_t);
  void record(Recording&,const std::vector<PosedMesh>&,DepthSlice,const SunFrame&) override;
  bool retired() const override { return !busy.load(); }
  SunResults read() override;
  std::atomic<bool> busy{false};
private:
  RayDevice d;
  TriangleScene scene;
  Ledger& ledger;
  Buffer depth,out,witness;
  Object<VkSampler> sampler;
  Object<VkDescriptorSetLayout> layout;
  Object<VkPipelineLayout> pipeLayout;
  Object<VkShaderModule> shader;
  Object<VkPipeline> pipe;
  Object<VkDescriptorPool> pool;
  Object<VkQueryPool> stamps;
  VkDescriptorSet set=VK_NULL_HANDLE;
  uint32_t width,height,count;
  std::array<double,5> cpu{};
  bool first=true,unread=false;
  void initPipeline(const std::vector<AlphaView>&);
public:
  ~Query() { if(set) ++ledger.byKind[size_t(Kind::descriptorSet)].destroyed; }
};
Pending::Pending(Query* q):owner(q) { owner->busy=true; }
Pending::~Pending() { owner->busy=false; }

Query::Query(const RayDevice& device,const IndexedSet& s,uint32_t placements,uint32_t w,uint32_t h)
: d(device),scene(device,s,placements,false),ledger(*scene.accounts),width(w),height(h),count(placements) {
  if(!d.indexedMaterials || !d.measure || !d.timestampBits || !w || !h || uint64_t(w)*h*4>d.maxStorageRange || w>16384 || h>16384 || !count || count>d.maxInstances || s.meshes.empty() ||
     s.textures.empty() || s.textures.size()>32) throw std::invalid_argument("unsupported measured scene");
  for(auto& t:s.textures) if(!t.view || !t.width || !t.height)throw std::invalid_argument("invalid alpha texture");
  depth.init(d,&ledger,Kind::depth,VkDeviceSize(w)*h*4,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT,false);
  out.init(d,&ledger,Kind::results,VkDeviceSize(w)*h*4,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
  witness.init(d,&ledger,Kind::results,((VkDeviceSize(w)*h+WitnessStride-1)/WitnessStride)*sizeof(AlphaWitness),
    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
  initPipeline(s.textures);
}
void Query::initPipeline(const std::vector<AlphaView>& views) {
  auto vk=d.vk; auto dev=vk->device();
  std::array<VkDescriptorSetLayoutBinding,8> b{};
  for(uint32_t i=0;i<b.size();++i) {
    b[i].binding=i; b[i].descriptorCount=i==6?32:1; b[i].stageFlags=VK_SHADER_STAGE_COMPUTE_BIT;
    b[i].descriptorType=i==0?VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR:
        i==6?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  }
  VkSamplerCreateInfo sc{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sc.magFilter=sc.minFilter=VK_FILTER_LINEAR;
  sc.addressModeU=sc.addressModeV=sc.addressModeW=VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
  sampler.init(d,&ledger,Kind::sampler,vk->vkDestroySampler);
  check(vk->vkCreateSampler(dev,&sc,sampler.allocator(),&sampler.value),"alpha sampler"); sampler.created();
  VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  sl.bindingCount=b.size(); sl.pBindings=b.data(); layout.init(d,&ledger,Kind::descriptorLayout,vk->vkDestroyDescriptorSetLayout);
  check(vk->vkCreateDescriptorSetLayout(dev,&sl,layout.allocator(),&layout.value),"sun descriptor layout"); layout.created();
  VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(SunFrame)+4};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount=1; pl.pSetLayouts=&layout.value; pl.pushConstantRangeCount=1; pl.pPushConstantRanges=&pc;
  pipeLayout.init(d,&ledger,Kind::pipelineLayout,vk->vkDestroyPipelineLayout);
  check(vk->vkCreatePipelineLayout(dev,&pl,pipeLayout.allocator(),&pipeLayout.value),"sun layout"); pipeLayout.created();
  VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  sm.codeSize=sizeof(warvk_rt_sun); sm.pCode=warvk_rt_sun;
  shader.init(d,&ledger,Kind::shader,vk->vkDestroyShaderModule);
  check(vk->vkCreateShaderModule(dev,&sm,shader.allocator(),&shader.value),"sun shader"); shader.created();
  shader.counts->logical+=sm.codeSize;
  VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cp.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
  cp.stage.module=shader.value;cp.stage.pName="main";cp.layout=pipeLayout.value;
  pipe.init(d,&ledger,Kind::pipeline,vk->vkDestroyPipeline);
  check(vk->vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&cp,pipe.allocator(),&pipe.value),"sun pipeline");pipe.created();
  VkDescriptorPoolSize sizes[]={{b[0].descriptorType,1},{b[1].descriptorType,6},{b[6].descriptorType,32}};
  VkDescriptorPoolCreateInfo po{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  po.maxSets=1;po.poolSizeCount=3;po.pPoolSizes=sizes;
  pool.init(d,&ledger,Kind::descriptorPool,vk->vkDestroyDescriptorPool);
  check(vk->vkCreateDescriptorPool(dev,&po,pool.allocator(),&pool.value),"sun descriptors");pool.created();
  VkDescriptorSetAllocateInfo sa{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  sa.descriptorPool=pool.value;sa.descriptorSetCount=1;sa.pSetLayouts=&layout.value;
  check(vk->vkAllocateDescriptorSets(dev,&sa,&set),"sun set");++ledger.byKind[size_t(Kind::descriptorSet)].created;
  VkWriteDescriptorSetAccelerationStructureKHR as{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
  as.accelerationStructureCount=1;as.pAccelerationStructures=&scene.top.handle.value;
  VkDescriptorImageInfo images[32];
  for(size_t i=0;i<32;++i) images[i]={sampler.value,views[i<views.size()?i:0].view,VK_IMAGE_LAYOUT_GENERAL};
  Buffer* resources[]={&scene.vertices,&scene.indices,&scene.materials,&depth,&out};
  VkDescriptorBufferInfo buffers[7]{};
  std::array<VkWriteDescriptorSet,8> writes{};
  for(uint32_t i=0;i<writes.size();++i) {
    auto& dst=writes[i];dst.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    dst.dstSet=set;dst.dstBinding=i;dst.descriptorCount=b[i].descriptorCount;dst.descriptorType=b[i].descriptorType;
    if(!i) dst.pNext=&as;
    else if(i==6) dst.pImageInfo=images;
    else { buffers[i-1]={i==7?witness.buffer.value:resources[i-1]->buffer.value,0,VK_WHOLE_SIZE};dst.pBufferInfo=&buffers[i-1]; }
  }
  vk->vkUpdateDescriptorSets(dev,writes.size(),writes.data(),0,nullptr);
  VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};qi.queryCount=10;qi.queryType=VK_QUERY_TYPE_TIMESTAMP;
  stamps.init(d,&ledger,Kind::timestamps,vk->vkDestroyQueryPool);
  check(vk->vkCreateQueryPool(dev,&qi,stamps.allocator(),&stamps.value),"sun timestamps"); stamps.created();
}
void Query::record(Recording& rec,const std::vector<PosedMesh>& pose,DepthSlice pixels,const SunFrame& f) {
  if(busy || unread || pose.size()!=count || f.width!=width || f.height!=height || !pixels.buffer)
    throw std::logic_error("unfinished or incompatible indexed frame");
  auto cmd=rec.begin(new Pending(this));auto vk=d.vk;
  vk->vkCmdResetQueryPool(cmd,stamps.value,0,10);
  using Clock=std::chrono::steady_clock;
  auto timed=[&](uint32_t i,auto body){
    vk->vkCmdWriteTimestamp2(cmd,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,stamps.value,2*i);
    auto start=Clock::now();body();cpu[i]=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    vk->vkCmdWriteTimestamp2(cmd,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,stamps.value,2*i+1);
  };
  VkBufferCopy copy{pixels.offset,0,VkDeviceSize(width)*height*4};
  sceneBarrier(d,cmd,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_WRITE_BIT,VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
  vk->vkCmdCopyBuffer(cmd,pixels.buffer,depth.buffer.value,1,&copy);
  scene.prepare(cmd,pose);
  timed(0,[&]{scene.buildBottom(cmd);});
  timed(1,[&]{scene.buildTop(cmd);});
  vk->vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipe.value);
  vk->vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeLayout.value,0,1,&set,0,nullptr);
  vk->vkCmdPushConstants(cmd,pipeLayout.value,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(f),&f);
  for(uint32_t mode=0;mode<2;++mode){
    vk->vkCmdPushConstants(cmd,pipeLayout.value,VK_SHADER_STAGE_COMPUTE_BIT,sizeof(f),4,&mode);
    timed(2+mode,[&]{rec.dispatch((width+7)/8,(height+7)/8);});
    if(!mode) sceneBarrier(d,cmd,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_READ_BIT|VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
  }
  uint32_t audit=2;
  vk->vkCmdPushConstants(cmd,pipeLayout.value,VK_SHADER_STAGE_COMPUTE_BIT,sizeof(f),4,&audit);
  sceneBarrier(d,cmd,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_READ_BIT|VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
  timed(4,[&]{rec.dispatch((width*height+64*WitnessStride-1)/(64*WitnessStride));});
  sceneBarrier(d,cmd,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,VK_PIPELINE_STAGE_2_HOST_BIT,VK_ACCESS_2_HOST_READ_BIT);
  rec.restore();unread=true;
}
SunResults Query::read() {
  if(busy || !unread) throw std::logic_error("indexed query read before completion");
  SunResults r{}; uint64_t stampsOut[10];
  check(d.vk->vkGetQueryPoolResults(d.vk->device(),stamps.value,0,10,sizeof(stampsOut),stampsOut,8,VK_QUERY_RESULT_64_BIT),"sun timestamps");
  for(int i=0;i<5;++i) r.gpuMs[i]=double((stampsOut[2*i+1]-stampsOut[2*i])&(UINT64_MAX>>(64-d.timestampBits)))*d.timestampPeriod*1e-6;
  r.cpuMs=cpu;
  if(!first) r.gpuMs[0]=r.cpuMs[0]=0;
  scene.releaseCold();
  r.buildScratch=scene.coldBytes;r.updateScratch=scene.updateBytes;r.peak=ledger.peakDeviceBytes();r.steady=ledger.liveDeviceBytes();r.resources=ledger.json();
  auto samples=static_cast<const AlphaWitness*>(witness.mapped);
  r.witnesses.assign(samples,samples+(size_t(width)*height+WitnessStride-1)/WitnessStride);
  auto p=static_cast<const uint32_t*>(out.mapped);r.pixels.assign(p,p+size_t(width)*height);first=false;unread=false;
  return r;
}
}
dxvk::Rc<IndexedQuery> IndexedQuery::create(const RayDevice& d,const IndexedSet& set,uint32_t n,uint32_t w,uint32_t h) {
  return new Query(d,set,n,w,h);
}
}
