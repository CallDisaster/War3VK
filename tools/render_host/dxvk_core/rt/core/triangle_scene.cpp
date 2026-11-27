#include "triangle_scene.h"
namespace warvk::rt::core {
constexpr auto asStage=VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
constexpr auto asRead=VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR;
constexpr auto asWrite=VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
constexpr auto input=VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR|
                     VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
constexpr auto meshUsage=input|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
struct GpuMesh { uint32_t vertex,index,texture,pad; float base,cutoff,pad2[2]; std::array<float,4> baseMetal; };
static_assert(sizeof(MeshVertex)==24 && sizeof(GpuMesh)==48);
void sceneBarrier(const RayDevice& d,VkCommandBuffer cmd,VkPipelineStageFlags2 from,VkAccessFlags2 written,
             VkPipelineStageFlags2 to,VkAccessFlags2 read) {
  VkMemoryBarrier2 m{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
  m.srcStageMask=from; m.srcAccessMask=written; m.dstStageMask=to; m.dstAccessMask=read;
  VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; di.memoryBarrierCount=1; di.pMemoryBarriers=&m;
  d.vk->vkCmdPipelineBarrier2(cmd,&di);
}
void TriangleScene::initScratch(std::unique_ptr<Buffer>& scratch,VkDeviceSize size) {
  scratch=std::make_unique<Buffer>();
  scratch->init(d,accounts,Kind::scratch,std::max<VkDeviceSize>(1,size)+d.scratchAlignment-1,
    VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,false);
}

TriangleScene::TriangleScene(const RayDevice& dev,const IndexedSet& s,uint32_t placements,bool compact,bool measured,dxvk::Rc<GpuUse> lifetime)
: d(dev),accountOwner(measured?std::make_unique<Ledger>():nullptr),accounts(accountOwner.get()),materialLifetime(std::move(lifetime)),count(placements),posed(placements) {
  if(!count || count>d.maxInstances || s.meshes.empty() || s.meshes.size()>0xffffff)
    throw std::invalid_argument("invalid scene cardinality");
  for(const auto& alpha:s.textures)alphaViews.push_back(alpha.view);
  uint64_t nv=0,ni=0,hitWords=0;
  std::vector<GpuMesh> meta;
  for(auto& m:s.meshes) {
    if(m.vertices.empty() || m.indices.empty() || m.indices.size()%3 || m.indices.size()/3>d.maxPrimitives ||
       m.texture>=s.textures.size() || *std::max_element(m.indices.begin(),m.indices.end())>=m.vertices.size())
      throw std::invalid_argument("invalid indexed mesh");
    if(!m.hitAttributes.empty() && m.hitAttributes.size()!=m.vertices.size())throw std::invalid_argument("secondary vertex count");
    meta.push_back({uint32_t(nv),uint32_t(ni),m.texture,uint32_t(hitWords),m.baseAlpha,m.cutoff,{0,m.doubleSided?1.f:0.f},m.baseMetal});
    hitWords+=m.hitAttributes.size()*2;
    nv+=m.vertices.size(); ni+=m.indices.size();
  }
  uint64_t attributeBase=nv*sizeof(MeshVertex)/4;
  uint64_t tintBase=attributeBase+hitWords;
  if(tintBase+4ull*count>UINT32_MAX)throw std::invalid_argument("ray vertex address range");
  tintOffset=hitWords?tintBase*4:0;
  vertexBytes=tintBase*4+(hitWords?sizeof(std::array<float,4>)*count:0); indexBytes=ni*4;
  if(std::max(vertexBytes,indexBytes)>d.maxStorageRange) throw std::invalid_argument("scene storage buffer range");
  vertices.init(d,accounts,Kind::vertices,vertexBytes,meshUsage,false);
  indices.init(d,accounts,Kind::indices,indexBytes,meshUsage,false);
  uploadV=std::make_unique<Buffer>(); uploadI=std::make_unique<Buffer>();
  uploadV->init(d,accounts,Kind::upload,vertexBytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,true);
  uploadI->init(d,accounts,Kind::upload,indexBytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,true);
  for(size_t i=0;i<s.meshes.size();++i) {
    auto& m=s.meshes[i]; auto& offset=meta[i];
    offset.pad+=uint32_t(attributeBase);
    if(!m.hitAttributes.empty()){
      std::memcpy(static_cast<uint32_t*>(uploadV->mapped)+offset.pad,m.hitAttributes.data(),m.hitAttributes.size()*8);
      uint32_t base=uint32_t(tintBase);std::memcpy(&offset.pad2[0],&base,sizeof(base));
    }
    std::memcpy(static_cast<MeshVertex*>(uploadV->mapped)+offset.vertex,m.vertices.data(),m.vertices.size()*sizeof(MeshVertex));
    std::memcpy(static_cast<uint32_t*>(uploadI->mapped)+offset.index,m.indices.data(),m.indices.size()*4);
    auto b=std::make_unique<Structure>();
    b->geometry.geometryType=VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    b->geometry.flags=m.masked?0:VK_GEOMETRY_OPAQUE_BIT_KHR;
    auto& tri=b->geometry.geometry.triangles;
    tri.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    tri.vertexFormat=VK_FORMAT_R32G32B32_SFLOAT; tri.vertexStride=sizeof(MeshVertex);
    tri.maxVertex=uint32_t(m.vertices.size()-1);
    tri.vertexData.deviceAddress=vertices.address+offset.vertex*sizeof(MeshVertex);
    tri.indexType=VK_INDEX_TYPE_UINT32; tri.indexData.deviceAddress=indices.address+offset.index*4ull;
    addresses.push_back(b->init(d,accounts,VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR,uint32_t(m.indices.size()/3),false,compact));
    coldBytes=std::max(coldBytes,b->scratchBytes); bottom.push_back(std::move(b)); masks.push_back(m.masked);
  }
  materials.init(d,accounts,Kind::materials,meta.size()*sizeof(GpuMesh),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true,meta.data());
  instances.init(d,accounts,Kind::instances,count*sizeof(VkAccelerationStructureInstanceKHR),input|VK_BUFFER_USAGE_TRANSFER_DST_BIT,false);
  top.geometry.geometryType=VK_GEOMETRY_TYPE_INSTANCES_KHR;
  auto& ins=top.geometry.geometry.instances;
  ins.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
  ins.data.deviceAddress=instances.address;
  top.init(d,accounts,VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,count,true);
  coldBytes=std::max(coldBytes,top.scratchBytes); updateBytes=top.updateScratchBytes;
  initScratch(coldScratch,coldBytes); initScratch(refitScratch,updateBytes);
  if(compact){
    VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    qi.queryType=VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR;qi.queryCount=uint32_t(bottom.size());
    compactSizes.init(d,accounts,Kind::timestamps,d.vk->vkDestroyQueryPool);
    check(d.vk->vkCreateQueryPool(d.vk->device(),&qi,compactSizes.allocator(),&compactSizes.value),"compaction sizes");
    compactSizes.created();
  }
}
void TriangleScene::prepare(VkCommandBuffer cmd,const std::vector<PosedMesh>& pose) {
  if(pose.size()!=count) throw std::invalid_argument("TLAS topology changed");
  sceneBarrier(d,cmd,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT,
    VK_PIPELINE_STAGE_2_TRANSFER_BIT|asStage,VK_ACCESS_2_TRANSFER_WRITE_BIT|asRead|asWrite);
  for(size_t i=0;i<pose.size();++i){
    auto mesh=pose[i].mesh;auto& dst=posed[i];dst={};
    dst.accelerationStructureReference=addresses.at(mesh);dst.mask=masks[mesh]?2:1;dst.instanceCustomIndex=mesh;
    std::memcpy(&dst.transform,pose[i].matrix.data(),sizeof(dst.transform));
  }
  auto bytes=pose.size()*sizeof(posed[0]);
  for(size_t offset=0;offset<bytes;offset+=65536)
    d.vk->vkCmdUpdateBuffer(cmd,instances.buffer.value,offset,std::min<size_t>(65536,bytes-offset),
      reinterpret_cast<const uint8_t*>(posed.data())+offset);
  if(tintOffset){
    bool changed=tints.size()!=pose.size();
    if(changed)tints.resize(pose.size());
    for(size_t i=0;i<pose.size();++i){
      changed|=pose[i].tint!=tints[i];tints[i]=pose[i].tint;
    }
    if(first)std::memcpy(static_cast<char*>(uploadV->mapped)+tintOffset,tints.data(),tints.size()*16);
    else if(changed)for(size_t i=0;i<tints.size();i+=4096)
      d.vk->vkCmdUpdateBuffer(cmd,vertices.buffer.value,tintOffset+i*16,std::min(tints.size()-i,size_t(4096))*16,tints.data()+i);
  }
  if(first){
    VkBufferCopy copy{0,0,vertexBytes};d.vk->vkCmdCopyBuffer(cmd,uploadV->buffer.value,vertices.buffer.value,1,&copy);
    copy.size=indexBytes;d.vk->vkCmdCopyBuffer(cmd,uploadI->buffer.value,indices.buffer.value,1,&copy);
  }
  sceneBarrier(d,cmd,VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,
    asStage|VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,asRead|VK_ACCESS_2_SHADER_READ_BIT);
}
void TriangleScene::build(VkCommandBuffer cmd,Structure& s,VkDeviceAddress scratch){
  s.build.scratchData.deviceAddress=(scratch+d.scratchAlignment-1)&~VkDeviceAddress(d.scratchAlignment-1);
  const auto* range=&s.range;d.dispatch.build(cmd,1,&s.build,&range);
}
void TriangleScene::buildBottom(VkCommandBuffer cmd){
  if(!first)return;
  if(compactSizes.value)d.vk->vkCmdResetQueryPool(cmd,compactSizes.value,0,uint32_t(bottom.size()));
  for(size_t i=0;i<bottom.size();++i){
    build(cmd,*bottom[i],coldScratch->address);
    sceneBarrier(d,cmd,asStage,asRead|asWrite,asStage,asRead|asWrite);
    if(compactSizes.value)d.dispatch.writeSizes(cmd,1,&bottom[i]->handle.value,
      VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR,compactSizes.value,uint32_t(i));
  }
}
void TriangleScene::buildTop(VkCommandBuffer cmd){
  bool update=!first && !rebuild;
  top.build.mode=update?VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR:VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
  top.build.srcAccelerationStructure=update?top.handle.value:VK_NULL_HANDLE;
  build(cmd,top,update?refitScratch->address:coldScratch->address);
  sceneBarrier(d,cmd,asStage,asWrite,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,asRead);
  first=rebuild=false;
}
struct TriangleScene::Update final : GpuUse {
  dxvk::Rc<TriangleScene> owner;
  std::vector<std::unique_ptr<Structure>> retired;
  bool build=false,copy=false;
  explicit Update(TriangleScene* s):owner(s){}
  ~Update(){if(build)owner->built=true;if(copy)owner->copied=true;}
};
void TriangleScene::recordFrame(Recording& rec,const std::vector<PosedMesh>& pose){
  dxvk::Rc<Update> use=new Update(this);auto cmd=rec.begin(use);
  constexpr auto rw=VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT;
  sceneBarrier(d,cmd,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,rw,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,rw);
  if(built && !compactionIssued){
    compactReady(cmd,use->retired);use->copy=compactionIssued=true;
  }
  if(copied && !coldReleased){releaseCold();coldReleased=true;}
  prepare(cmd,pose);buildBottom(cmd);buildTop(cmd);
  if(firstSubmission){use->build=true;firstSubmission=false;}
  rec.restore();
}
void TriangleScene::releaseCold(){uploadV.reset();uploadI.reset();coldScratch.reset();}
void TriangleScene::compactReady(VkCommandBuffer cmd,std::vector<std::unique_ptr<Structure>>& retired){
  if(!compactSizes.value || uncompactedBytes)return;
  std::vector<uint64_t> sizes(bottom.size());
  check(d.vk->vkGetQueryPoolResults(d.vk->device(),compactSizes.value,0,uint32_t(sizes.size()),sizes.size()*8,sizes.data(),8,VK_QUERY_RESULT_64_BIT),"compact sizes");
  for(size_t i=0;i<bottom.size();++i){
    auto& old=*bottom[i];uncompactedBytes+=old.storage.memory.charge;
    if(!sizes[i] || sizes[i]>=old.storage.memory.charge){compactedBytes+=old.storage.memory.charge;continue;}
    auto replacement=std::make_unique<Structure>();
    addresses[i]=replacement->allocate(d,accounts,Kind::blas,VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR,sizes[i]);
    VkCopyAccelerationStructureInfoKHR copy{VK_STRUCTURE_TYPE_COPY_ACCELERATION_STRUCTURE_INFO_KHR};
    copy.src=old.handle.value;copy.dst=replacement->handle.value;copy.mode=VK_COPY_ACCELERATION_STRUCTURE_MODE_COMPACT_KHR;
    d.dispatch.copy(cmd,&copy);compactedBytes+=replacement->storage.memory.charge;
    retired.push_back(std::move(bottom[i]));bottom[i]=std::move(replacement);
  }
  sceneBarrier(d,cmd,asStage,asWrite,asStage,asRead);
  rebuild=!retired.empty();
}
}
