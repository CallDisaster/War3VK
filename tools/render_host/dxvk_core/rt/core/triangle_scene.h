#pragma once
#include "indexed_geometry.h"
#include "structure.h"

namespace warvk::rt::core {
// Device geometry and material resources shared by consumers. Producer views
// and this scene must outlive the last recorded consumer.
class TriangleScene final : public GpuUse {
public:
  TriangleScene(const RayDevice&,const IndexedSet&,uint32_t placements,bool compact,bool measured=true,dxvk::Rc<GpuUse> materialLifetime={});
  // Record once per posed frame, before any number of visibility consumers.
  void recordFrame(Recording&,const std::vector<PosedMesh>&);
  void prepare(VkCommandBuffer,const std::vector<PosedMesh>&);
  void buildBottom(VkCommandBuffer);
  void buildTop(VkCommandBuffer);
  void releaseCold();
  void compactReady(VkCommandBuffer,std::vector<std::unique_ptr<Structure>>& retired);

  std::vector<VkImageView> alphaViews;
  RayDevice d;
private:
  std::unique_ptr<Ledger> accountOwner;
public:
  Ledger* accounts;
  Buffer vertices,indices,materials;
  Structure top;
  VkDeviceSize coldBytes=0,updateBytes=0;
  uint64_t uncompactedBytes=0,compactedBytes=0;
private:
  dxvk::Rc<GpuUse> materialLifetime;
  struct Update;
  std::atomic<bool> built{false},copied{false};
  bool firstSubmission=true,compactionIssued=false,coldReleased=false;
  uint32_t count;
  Buffer instances;
  std::unique_ptr<Buffer> uploadV,uploadI,coldScratch,refitScratch;
  std::vector<std::unique_ptr<Structure>> bottom;
  std::vector<VkDeviceAddress> addresses;
  std::vector<bool> masks;
  std::vector<VkAccelerationStructureInstanceKHR> posed;
  Object<VkQueryPool> compactSizes;
  VkDeviceSize vertexBytes=0,indexBytes=0,tintOffset=0;
  std::vector<std::array<float,4>> tints;
  bool first=true,rebuild=false;
  void initScratch(std::unique_ptr<Buffer>&,VkDeviceSize);
  void build(VkCommandBuffer,Structure&,VkDeviceAddress);
};
void sceneBarrier(const RayDevice&,VkCommandBuffer,VkPipelineStageFlags2,VkAccessFlags2,VkPipelineStageFlags2,VkAccessFlags2);
}
