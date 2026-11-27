#include "query_resources.h"
#include <new>

namespace warvk::rt::core {
namespace {
struct Header { void* allocation; size_t bytes; Counts* owner; };
}
void ByteUsage::add(uint64_t bytes) {
  const uint64_t current = live.fetch_add(bytes) + bytes;
  uint64_t previous = peak.load();
  while (previous < current && !peak.compare_exchange_weak(previous, current)) { }
}
Counts::Counts() {
  callbacks.pUserData = this;
  callbacks.pfnAllocation = allocate;
  callbacks.pfnReallocation = reallocate;
  callbacks.pfnFree = free;
}
void* VKAPI_PTR Counts::allocate(void* user, size_t bytes, size_t align, VkSystemAllocationScope) {
  align = std::max(align, alignof(Header));
  if (bytes > SIZE_MAX - align - sizeof(Header)) return nullptr;
  void* raw = std::malloc(bytes + align + sizeof(Header));
  if (!raw) return nullptr;
  uintptr_t addr = (uintptr_t(raw) + sizeof(Header) + align - 1) & ~(uintptr_t(align)-1);
  new (reinterpret_cast<Header*>(addr)-1) Header{raw, bytes, static_cast<Counts*>(user)};
  auto& c = *static_cast<Counts*>(user);
  uint64_t current = c.hostLive.fetch_add(bytes) + bytes, peak = c.hostPeak.load();
  while (peak < current && !c.hostPeak.compare_exchange_weak(peak, current)) { }
  return reinterpret_cast<void*>(addr);
}
void VKAPI_PTR Counts::free(void*, void* ptr) {
  if (!ptr) return;
  auto* h = static_cast<Header*>(ptr)-1;
  h->owner->hostLive.fetch_sub(h->bytes);
  std::free(h->allocation);
}
void* VKAPI_PTR Counts::reallocate(void* user, void* old, size_t bytes, size_t align, VkSystemAllocationScope scope) {
  if (!bytes) { free(user, old); return nullptr; }
  void* p = allocate(user, bytes, align, scope);
  if (old && p) {
    std::memcpy(p, old, std::min(bytes, (static_cast<Header*>(old)-1)->bytes));
    free(user, old);
  }
  return p;
}
uint64_t Ledger::liveHandles() const {
  uint64_t live = 0;
  for (const auto& c : byKind) live += c.created.load() - c.destroyed.load();
  return live;
}
std::string Ledger::json() const {
  std::ostringstream out;
  out << '{';
  for (size_t i = 0; i < names.size(); ++i) {
    auto& c = byKind[i];
    if (i>=size_t(Kind::indices) && !c.created) continue;
    if (i) out << ',';
    out << '"' << names[i] << "\":{\"created\":" << c.created << ",\"destroyed\":" << c.destroyed
        << ",\"payload_bytes\":" << c.logical << ",\"allocation_bytes\":" << c.allocated
        << ",\"build_scratch_bytes\":" << c.buildScratchBytes
        << ",\"driver_host_peak_bytes\":" << c.hostPeak << ",\"driver_host_live_bytes\":" << c.hostLive << '}';
  }
  out << '}';
  return out.str();
}
std::shared_ptr<Accounting> makeAccounting() { return std::make_shared<Ledger>(); }

void Buffer::init(const RayDevice& d, Ledger* ledger, Kind kind, VkDeviceSize bytes,
    VkBufferUsageFlags usage, bool cpu, const void* initial) {
  vk = d.vk;
  auto dev = vk->device();
  buffer.init(d, ledger, kind, vk->vkDestroyBuffer);
  memory.init(d, ledger, kind, vk->vkFreeMemory);
  VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  ci.size = bytes;
  ci.usage = usage;
  check(vk->vkCreateBuffer(dev, &ci, buffer.allocator(), &buffer.value), "create query buffer");
  buffer.created();
  VkMemoryRequirements requirements;
  vk->vkGetBufferMemoryRequirements(dev, buffer.value, &requirements);
  const VkMemoryPropertyFlags flags = cpu ?
    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
  uint32_t type = 0;
  for (; type < d.memory.memoryTypeCount; ++type)
    if ((requirements.memoryTypeBits & (1u << type)) && (d.memory.memoryTypes[type].propertyFlags & flags) == flags) break;
  if (type == d.memory.memoryTypeCount) throw std::runtime_error("no suitable query memory type");
  VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
  dedicated.buffer = buffer.value;
  VkMemoryAllocateFlagsInfo af{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, &dedicated};
  bool addressed = usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
  af.flags = addressed ? VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT : 0;
  VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &af};
  alloc.allocationSize = requirements.size;
  alloc.memoryTypeIndex = type;
  check(vk->vkAllocateMemory(dev, &alloc, memory.allocator(), &memory.value), "allocate query memory");
  memory.created();
  memory.charge = requirements.size;
  if (ledger) {
    buffer.counts->logical += bytes;
    memory.counts->allocated += requirements.size;

    memory.budget = &ledger->deviceBytes;
    memory.budget->add(memory.charge);
  }
  check(vk->vkBindBufferMemory(dev, buffer.value, memory.value, 0), "bind query memory");
  if (addressed) {
    VkBufferDeviceAddressInfo ai{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
    ai.buffer = buffer.value;
    address = vk->vkGetBufferDeviceAddress(dev, &ai);
    if (!address) throw std::runtime_error("zero query buffer address");
  }
  if (cpu) {
    check(vk->vkMapMemory(dev, memory.value, 0, VK_WHOLE_SIZE, 0, &mapped), "map query memory");
    if (initial) std::memcpy(mapped, initial, size_t(bytes));
  }
}
}
