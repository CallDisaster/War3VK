#include "structure.h"
#include <warvk_rt_query.h>
#include <chrono>
#include <cmath>

namespace warvk::rt::core {
namespace {
using Clock = std::chrono::steady_clock;
constexpr auto inputUsage = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
static_assert(sizeof(Vertex) == 32 && offsetof(Vertex, u) == 16);
static_assert(sizeof(Material) == 16 && sizeof(Ray) == 32 && sizeof(Hit) == 16);

class Ticket final : public QueryTicket {
public:
  std::shared_ptr<Accounting> accounting;
  RayDevice device;
  Buffer result;
  Object<VkQueryPool> timestamps;
  std::array<double,3> cpuMs{};
  uint32_t count = 0;
  std::atomic<bool> released{false};

  Ticket(const RayDevice& d, std::shared_ptr<Accounting> a) : accounting(std::move(a)), device(d) { }
  bool retired() const override { return released.load(std::memory_order_acquire); }
  Sample read() const override {
    if (!retired()) throw std::logic_error("query resources still recorded or in flight");
    Sample sample;
    auto ptr = static_cast<const Hit*>(result.mapped);
    sample.hits.assign(ptr, ptr + count);
    sample.measured = device.measure;
    sample.cpuMs = cpuMs;
    if (timestamps.value) {
      uint64_t values[6]{};
      auto rv = device.vk->vkGetQueryPoolResults(device.vk->device(), timestamps.value, 0, 6,
        sizeof(values), values, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT);
      if (rv != VK_NOT_READY) check(rv, "read query timestamps");
      if (rv == VK_SUCCESS) {
        const uint64_t mask = UINT64_MAX >> (64-device.timestampBits);
        for (size_t i=0; i<3; ++i)
          sample.gpuMs[i] = double((values[2*i+1]-values[2*i]) & mask) * device.timestampPeriod * 1e-6;
        sample.gpuAvailable = true;
      }
    }
    return sample;
  }
};
// First member destroys last, after all handles/backing have been released.
struct Retirement {
  dxvk::Rc<Ticket> ticket;
  ~Retirement() { ticket->released.store(true, std::memory_order_release); }
};
struct Work final : GpuUse {
  Retirement retirement;
  Buffer vertices, instances, material, rays, scratch;
  Structure blas, tlas;
  Object<VkDescriptorSetLayout> layout;
  Object<VkPipelineLayout> pipelineLayout;
  Object<VkShaderModule> shader;
  Object<VkPipeline> pipeline;
  Object<VkDescriptorPool> pool;
  VkDescriptorSet set = VK_NULL_HANDLE;
  Counts* setCounts = nullptr;
  explicit Work(const dxvk::Rc<Ticket>& t) : retirement{t} { }
  ~Work() { if (setCounts && set) ++setCounts->destroyed; }

  void bindResources(const RayDevice& d, Ledger* ledger, const Ticket& ticket) {
    auto vk = d.vk;
    auto dev = vk->device();
    std::array<VkDescriptorSetLayoutBinding,5> bindings{};
    for (uint32_t i=0; i<bindings.size(); ++i) {
      bindings[i].binding = i;
      bindings[i].descriptorCount = 1;
      bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
      bindings[i].descriptorType = i ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    }
    VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    sl.bindingCount = bindings.size();
    sl.pBindings = bindings.data();
    layout.init(d,ledger,Kind::descriptorLayout,vk->vkDestroyDescriptorSetLayout);
    check(vk->vkCreateDescriptorSetLayout(dev,&sl,layout.allocator(),&layout.value),"create query descriptor layout");
    layout.created();
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &layout.value;
    pipelineLayout.init(d,ledger,Kind::pipelineLayout,vk->vkDestroyPipelineLayout);
    check(vk->vkCreatePipelineLayout(dev,&pl,pipelineLayout.allocator(),&pipelineLayout.value),"create query pipeline layout");
    pipelineLayout.created();
    VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    sm.codeSize = sizeof(warvk_rt_query);
    sm.pCode = warvk_rt_query;
    shader.init(d,ledger,Kind::shader,vk->vkDestroyShaderModule);
    check(vk->vkCreateShaderModule(dev,&sm,shader.allocator(),&shader.value),"create query shader");
    shader.created();
    if (shader.counts) shader.counts->logical += sm.codeSize;
    VkComputePipelineCreateInfo pipe{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pipe.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    pipe.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipe.stage.module = shader.value;
    pipe.stage.pName = "main";
    pipe.layout = pipelineLayout.value;
    pipeline.init(d,ledger,Kind::pipeline,vk->vkDestroyPipeline);
    check(vk->vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&pipe,pipeline.allocator(),&pipeline.value),"create query pipeline");
    pipeline.created();
    VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR,1},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,4}};
    VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pc.maxSets = 1; pc.poolSizeCount = 2; pc.pPoolSizes = sizes;
    pool.init(d,ledger,Kind::descriptorPool,vk->vkDestroyDescriptorPool);
    check(vk->vkCreateDescriptorPool(dev,&pc,pool.allocator(),&pool.value),"create query pool for descriptors");
    pool.created();
    VkDescriptorSetAllocateInfo sa{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    sa.descriptorPool = pool.value; sa.descriptorSetCount = 1; sa.pSetLayouts = &layout.value;
    check(vk->vkAllocateDescriptorSets(dev,&sa,&set),"allocate query descriptor set");
    if (ledger) { setCounts = &ledger->byKind[size_t(Kind::descriptorSet)]; ++setCounts->created; }
    VkWriteDescriptorSetAccelerationStructureKHR as{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
    as.accelerationStructureCount = 1; as.pAccelerationStructures = &tlas.handle.value;
    std::array<VkDescriptorBufferInfo,4> buffers{};
    buffers[0].buffer = vertices.buffer.value;
    buffers[1].buffer = material.buffer.value;
    buffers[2].buffer = rays.buffer.value;
    buffers[3].buffer = ticket.result.buffer.value;
    std::array<VkWriteDescriptorSet,5> writes{};
    for (uint32_t i=0; i<writes.size(); ++i) {
      auto& write = writes[i];
      write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      write.dstSet = set; write.dstBinding = i; write.descriptorCount = 1; write.descriptorType = bindings[i].descriptorType;
      if (i) { buffers[i-1].range = VK_WHOLE_SIZE; write.pBufferInfo = &buffers[i-1]; }
      else write.pNext = &as;
    }
    vk->vkUpdateDescriptorSets(dev,writes.size(),writes.data(),0,nullptr);
  }
};
void barrier(const RayDevice& d,VkCommandBuffer cmd,VkPipelineStageFlags2 src,VkAccessFlags2 srcAccess,
    VkPipelineStageFlags2 dst,VkAccessFlags2 dstAccess) {
  VkMemoryBarrier2 m{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
  m.srcStageMask=src; m.srcAccessMask=srcAccess; m.dstStageMask=dst; m.dstAccessMask=dstAccess;
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.memoryBarrierCount=1; dep.pMemoryBarriers=&m;
  d.vk->vkCmdPipelineBarrier2(cmd,&dep);
}
}

dxvk::Rc<QueryTicket> recordQuery(const RayDevice& d, Recording& recording, const Scene& scene,
    const std::vector<Ray>& rays, const std::shared_ptr<Accounting>& accounting) {
  validateScene(scene,rays);
  if (d.measure && !d.timestampBits)
    throw std::runtime_error("measured ray dispatch requires queue timestamps");
  if (scene.vertices.size()/3 > d.maxPrimitives || scene.instances.size() > d.maxInstances)
    throw std::invalid_argument("query exceeds acceleration structure limits of selected device");
  if (bool(accounting) != d.measure) throw std::invalid_argument("query measurement ownership mismatch");
  auto* ledger = dynamic_cast<Ledger*>(accounting.get());
  if (accounting && !ledger) throw std::invalid_argument("foreign query accounting");
  dxvk::Rc<Ticket> t = new Ticket(d, accounting);
  dxvk::Rc<Work> w = new Work(t);
  t->count = uint32_t(rays.size());
  w->vertices.init(d,ledger,Kind::vertices,scene.vertices.size()*sizeof(Vertex),
    inputUsage | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true,scene.vertices.data());
  auto& triangles = w->blas.geometry.geometry.triangles;
  w->blas.geometry.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
  triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
  triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
  triangles.vertexData.deviceAddress = w->vertices.address;
  triangles.vertexStride = sizeof(Vertex);
  triangles.maxVertex = uint32_t(scene.vertices.size()-1);
  triangles.indexType = VK_INDEX_TYPE_NONE_KHR;
  auto blasAddress = w->blas.init(d,ledger,VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR,uint32_t(scene.vertices.size()/3));
  std::vector<VkAccelerationStructureInstanceKHR> instances(scene.instances.size());
  std::vector<Material> materials;
  for (uint32_t i=0; i<instances.size(); ++i) {
    auto& dst = instances[i]; auto& src = scene.instances[i];
    static_assert(sizeof(dst.transform) == sizeof(src.objectToWorld));
    std::memcpy(&dst.transform,src.objectToWorld.data(),sizeof(dst.transform));
    dst.instanceCustomIndex = i; dst.mask = 255;
    dst.flags = src.material.masked ? VK_GEOMETRY_INSTANCE_FORCE_NO_OPAQUE_BIT_KHR : VK_GEOMETRY_INSTANCE_FORCE_OPAQUE_BIT_KHR;
    dst.accelerationStructureReference = blasAddress;
    materials.push_back(src.material);
  }
  w->instances.init(d,ledger,Kind::instances,instances.size()*sizeof(instances[0]),inputUsage,true,instances.data());
  w->tlas.geometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
  auto& inst = w->tlas.geometry.geometry.instances;
  inst.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
  inst.data.deviceAddress = w->instances.address;
  w->tlas.init(d,ledger,VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,uint32_t(instances.size()));
  auto align = VkDeviceSize(d.scratchAlignment);
  w->scratch.init(d,ledger,Kind::scratch,std::max(w->blas.scratchBytes,w->tlas.scratchBytes)+align-1,
    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,false);
  auto aligned = (w->scratch.address+align-1) & ~(align-1);
  w->blas.build.scratchData.deviceAddress = w->tlas.build.scratchData.deviceAddress = aligned;
  w->material.init(d,ledger,Kind::materials,materials.size()*sizeof(Material),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true,materials.data());
  w->rays.init(d,ledger,Kind::rays,rays.size()*sizeof(Ray),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true,rays.data());
  t->result.init(d,ledger,Kind::results,rays.size()*sizeof(Hit),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
  std::memset(t->result.mapped,0xcd,rays.size()*sizeof(Hit));
  w->bindResources(d,ledger,*t);
  if (d.measure && d.timestampBits) {
    VkQueryPoolCreateInfo ci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    ci.queryType = VK_QUERY_TYPE_TIMESTAMP; ci.queryCount = 6;
    t->timestamps.init(d,ledger,Kind::timestamps,d.vk->vkDestroyQueryPool);
    check(d.vk->vkCreateQueryPool(d.vk->device(),&ci,t->timestamps.allocator(),&t->timestamps.value),"create timestamps");
    t->timestamps.created();
  }
  auto cmd = recording.begin(w);
  auto queries = t->timestamps.value;
  if (queries) d.vk->vkCmdResetQueryPool(cmd,queries,0,6);
  auto timed = [&](uint32_t index, const auto& record) {
    if (!d.measure) { record(); return; }
    if (queries) d.vk->vkCmdWriteTimestamp2(cmd,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,queries,2*index);
    auto start = Clock::now();
    record();
    t->cpuMs[index] = std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    if (queries) d.vk->vkCmdWriteTimestamp2(cmd,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,queries,2*index+1);
  };
  auto build = [&](Structure& s) {
    const auto* range=&s.range;
    d.dispatch.build(cmd,1,&s.build,&range);
  };
  constexpr auto asStage=VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
  constexpr auto asWrite=VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR, asRead=VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR;
  // Queue submission makes the pre-submit coherent host writes available.
  timed(0,[&]{build(w->blas);});
  barrier(d,cmd,asStage,asWrite|asRead,asStage,asRead|asWrite);
  timed(1,[&]{build(w->tlas);});
  barrier(d,cmd,asStage,asWrite,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,asRead);
  d.vk->vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,w->pipeline.value);
  d.vk->vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,w->pipelineLayout.value,0,1,&w->set,0,nullptr);
  timed(2,[&]{recording.dispatch(t->count);});
  barrier(d,cmd,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
    VK_PIPELINE_STAGE_2_HOST_BIT,VK_ACCESS_2_HOST_READ_BIT);
  // Restore the stock context and both descriptor heaps after the private set.
  recording.restore();
  return t;
}
}
