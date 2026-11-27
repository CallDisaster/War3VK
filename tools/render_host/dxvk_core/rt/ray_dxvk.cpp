#include "ray_dxvk.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace warvk::rt {
using core::RayDevice;
namespace {
constexpr std::array extensions = {VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,
  VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME, VK_KHR_RAY_QUERY_EXTENSION_NAME};

struct Request {
  dxvk::DxvkAdapter& adapter;
  std::string_view missing;
  RayDevice& info;
  bool enabled = false;
  const char* reason = nullptr;

  const char* probe() {
    auto vk = adapter.vki();
    auto gpu = adapter.handle();
    uint32_t count = 0;
    if (vk->vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, nullptr) != VK_SUCCESS)
      return "extension enumeration";
    std::vector<VkExtensionProperties> reported(count);
    if (vk->vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, reported.data()) != VK_SUCCESS)
      return "extension enumeration";
    for (auto ext : extensions) {
      if (missing == ext || std::none_of(reported.begin(), reported.end(),
          [ext](const auto& e){ return !std::strcmp(ext, e.extensionName); }))
        return ext;
    }
    VkPhysicalDeviceRayQueryFeaturesKHR rq{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR as{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR, &rq};
    VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &as};
    vk->vkGetPhysicalDeviceFeatures2(gpu, &features);
    if (missing == "rayQuery" || !rq.rayQuery) return "rayQuery";
    if (missing == "accelerationStructure" || !as.accelerationStructure) return "accelerationStructure";
    if (missing == "bufferDeviceAddress" || !adapter.features().vk12.bufferDeviceAddress) return "bufferDeviceAddress";
    VkFormatProperties format{};
    vk->vkGetPhysicalDeviceFormatProperties(gpu, VK_FORMAT_R32G32B32_SFLOAT, &format);
    if (missing == "vertexFormat" || !(format.bufferFeatures & VK_FORMAT_FEATURE_ACCELERATION_STRUCTURE_VERTEX_BUFFER_BIT_KHR))
      return "vertexFormat";
    vk->vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, nullptr);
    std::vector<VkQueueFamilyProperties> queues(count);
    vk->vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, queues.data());
    auto& queue = queues.at(adapter.findQueueFamilies().graphics);
    if (missing == "computeQueue" || !(queue.queueFlags & VK_QUEUE_COMPUTE_BIT)) return "computeQueue";
    VkPhysicalDeviceAccelerationStructurePropertiesKHR props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
    VkPhysicalDeviceProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &props};
    vk->vkGetPhysicalDeviceProperties2(gpu, &properties);
    const auto& limits = properties.properties.limits;
    if (missing == "limits" || !props.maxGeometryCount || !props.maxPrimitiveCount || props.maxInstanceCount < 2
        || !props.maxPerStageDescriptorAccelerationStructures || !props.maxDescriptorSetAccelerationStructures
        || limits.maxPerStageDescriptorStorageBuffers < 4 || limits.maxDescriptorSetStorageBuffers < 4
        || !props.minAccelerationStructureScratchOffsetAlignment) return "limits";
    info.maxPrimitives = props.maxPrimitiveCount;
    info.maxInstances = props.maxInstanceCount;
    info.maxStorageRange = limits.maxStorageBufferRange;
    info.indexedMaterials = adapter.features().vk12.shaderSampledImageArrayNonUniformIndexing && limits.maxPerStageDescriptorSamplers>=32 && limits.maxPerStageDescriptorSampledImages>=32 && limits.maxPerStageDescriptorStorageBuffers>=6 && limits.maxPerStageResources>=39 && limits.maxDescriptorSetSamplers>=32 && limits.maxDescriptorSetSampledImages>=32 && limits.maxDescriptorSetStorageBuffers>=6;
    info.directMaterials=info.indexedMaterials && limits.maxColorAttachments>=7 && limits.maxFragmentOutputAttachments>=7 &&
      limits.maxPerStageDescriptorSampledImages>=74 && limits.maxDescriptorSetSampledImages>=74 &&
      limits.maxPerStageDescriptorSamplers>=68 && limits.maxDescriptorSetSamplers>=68 &&
      limits.maxPerStageDescriptorStorageImages>=3 && limits.maxDescriptorSetStorageImages>=3 && limits.maxPerStageResources>=85;
    info.timestampBits = queue.timestampValidBits;
    info.timestampPeriod = limits.timestampPeriod;
    info.scratchAlignment = props.minAccelerationStructureScratchOffsetAlignment;
    info.memory = adapter.memoryProperties();
    return nullptr;
  }

  static VkResult create(void* user, const VkDeviceCreateInfo& stock, VkDevice* out) {
    auto& r = *static_cast<Request*>(user);
    auto vk = r.adapter.vki();
    VkPhysicalDevice gpu = r.adapter.handle();
    // Keep the stock create info and adapter capability cache immutable for fallback.
    VkDeviceCreateInfo optional = stock;
    std::vector<const char*> names(stock.ppEnabledExtensionNames, stock.ppEnabledExtensionNames + stock.enabledExtensionCount);
    for (auto ext : extensions)
      if (std::none_of(names.begin(), names.end(), [ext](auto n){ return !std::strcmp(n, ext); })) names.push_back(ext);
    VkPhysicalDeviceRayQueryFeaturesKHR rq{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR as{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
    rq.rayQuery = as.accelerationStructure = VK_TRUE;
    as.pNext = const_cast<void*>(stock.pNext);
    rq.pNext = &as;
    optional.pNext = &rq;
    optional.enabledExtensionCount = uint32_t(names.size());
    optional.ppEnabledExtensionNames = names.data();
    auto rv = r.missing == "create" ? VK_ERROR_FEATURE_NOT_PRESENT : vk->vkCreateDevice(gpu, &optional, nullptr, out);
    if (rv == VK_SUCCESS) {
      auto get = reinterpret_cast<PFN_vkGetDeviceProcAddr>(vk->sym("vkGetDeviceProcAddr"));
      auto& d = r.info.dispatch;
      d.create = reinterpret_cast<decltype(d.create)>(get(*out, "vkCreateAccelerationStructureKHR"));
      d.destroy = reinterpret_cast<decltype(d.destroy)>(get(*out, "vkDestroyAccelerationStructureKHR"));
      d.sizes = reinterpret_cast<decltype(d.sizes)>(get(*out, "vkGetAccelerationStructureBuildSizesKHR"));
      d.address = reinterpret_cast<decltype(d.address)>(get(*out, "vkGetAccelerationStructureDeviceAddressKHR"));
      d.build = reinterpret_cast<decltype(d.build)>(get(*out, "vkCmdBuildAccelerationStructuresKHR"));
      d.copy=reinterpret_cast<decltype(d.copy)>(get(*out,"vkCmdCopyAccelerationStructureKHR"));
      d.writeSizes=reinterpret_cast<decltype(d.writeSizes)>(get(*out,"vkCmdWriteAccelerationStructuresPropertiesKHR"));
      if (d.copy && d.writeSizes && d.create && d.destroy && d.sizes && d.address && d.build && r.missing != "dispatch") {
        r.enabled = true;
        return VK_SUCCESS;
      }
      reinterpret_cast<PFN_vkDestroyDevice>(get(*out, "vkDestroyDevice"))(*out, nullptr);
      *out = VK_NULL_HANDLE;
      r.reason = "dispatch";
    } else {
      if (rv == VK_ERROR_DEVICE_LOST) return rv;
      r.reason = "optional vkCreateDevice";
    }
    return vk->vkCreateDevice(gpu, &stock, nullptr, out);
  }
};
}

dxvk::Rc<dxvk::DxvkDevice> createRequestedDevice(dxvk::DxvkAdapter& adapter,
    std::unique_ptr<RayDevice>& result, bool measure, std::string_view forcedMissing) {
  auto ray = std::make_unique<RayDevice>();
  Request request{adapter, forcedMissing, *ray};
  request.reason = request.probe();
  auto device = request.reason ? adapter.createDevice() : adapter.createDevice(Request::create, &request);
  if (request.enabled) {
    ray->vk = device->vkd();
    ray->measure = measure;
    result = std::move(ray);
    dxvk::Logger::info("Ray query device enabled");
  } else {
    result.reset();
    dxvk::Logger::info(dxvk::str::format("Ray query unavailable; using stock device: ", request.reason));
  }
  return device;
}

VkCommandBuffer DxvkRecording::begin(dxvk::Rc<core::GpuUse> lifetime) {
  list = context.beginExternalRendering();
  list->track(std::move(lifetime));
  return list->getExecCommandBuffer();
}
void DxvkRecording::dispatch(uint32_t count,uint32_t y) {
  list->cmdDispatch(dxvk::DxvkCmdBuffer::ExecBuffer,count,y,1);
}
void DxvkRecording::restore() {
  context.beginExternalRendering();
  list = nullptr;
}
}
