#pragma once

#include "query.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace warvk::rt::core {
enum class Kind { vertices, instances, materials, rays, results, blas, tlas, scratch,
  descriptorLayout, descriptorPool, descriptorSet, pipelineLayout, shader, pipeline, timestamps, indices, upload, depth, sampler, count };
constexpr std::array names = {"vertices","instances","materials","rays","results","blas","tlas","scratch",
  "descriptor_layout","descriptor_pool","descriptor_set","pipeline_layout","shader","pipeline","timestamps","indices","upload","depth","sampler"};
static_assert(names.size() == size_t(Kind::count));

inline void check(VkResult result, const char* operation) {
  if (result != VK_SUCCESS)
    throw std::runtime_error(std::string(operation) + " VkResult=" + std::to_string(result));
}

struct ByteUsage {
  std::atomic<uint64_t> live{0}, peak{0};
  void add(uint64_t bytes);
};

struct Counts {
  std::atomic<uint64_t> created{0}, destroyed{0}, logical{0}, allocated{0}, hostLive{0}, hostPeak{0};
  std::atomic<uint64_t> buildScratchBytes{0};
  VkAllocationCallbacks callbacks{};
  Counts();

  static void* VKAPI_PTR allocate(void* user, size_t bytes, size_t align, VkSystemAllocationScope);
  static void* VKAPI_PTR reallocate(void* user, void* old, size_t bytes, size_t align, VkSystemAllocationScope scope);
  static void VKAPI_PTR free(void* user, void* ptr);
};
class Ledger final : public Accounting {
public:
  std::array<Counts, names.size()> byKind;
  ByteUsage deviceBytes;
  uint64_t liveHandles() const override;
  uint64_t liveDeviceBytes() const override { return deviceBytes.live.load(); }
  uint64_t peakDeviceBytes() const override { return deviceBytes.peak.load(); }
  std::string json() const override;
};

// Each Vulkan object stores its destruction routine and the allocator used
// for creation. Handles are zero-initialized across partial construction.
template<typename T>
struct Object {
  T value = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  void (VKAPI_PTR *destroy)(VkDevice, T, const VkAllocationCallbacks*) = nullptr;
  Counts* counts = nullptr;
  ByteUsage* budget = nullptr;
  VkDeviceSize charge = 0;
  Object() = default;
  Object(const Object&) = delete;
  Object& operator=(const Object&) = delete;
  const VkAllocationCallbacks* allocator() const { return counts ? &counts->callbacks : nullptr; }
  template<typename F> void init(const RayDevice& d, Ledger* ledger, Kind k, F del) {
    device = d.vk->device(); destroy = del;
    if (ledger) counts = &ledger->byKind[size_t(k)];
  }
  void created() { if (counts) ++counts->created; }
  ~Object() {
    if (value) {
      destroy(device, value, allocator());
      if (budget) budget->live.fetch_sub(charge);
      if (counts) ++counts->destroyed;
    }
  }
};

struct Buffer {
  // Memory must outlive the bound buffer.
  Object<VkDeviceMemory> memory;
  Object<VkBuffer> buffer;
  VkDeviceAddress address = 0;
  void* mapped = nullptr;
  dxvk::Rc<dxvk::vk::DeviceFn> vk;
  void init(const RayDevice& device, Ledger* ledger, Kind kind, VkDeviceSize bytes,
    VkBufferUsageFlags usage, bool cpu, const void* initial = nullptr);
  ~Buffer() { if (mapped) vk->vkUnmapMemory(vk->device(), memory.value); }
};
}
