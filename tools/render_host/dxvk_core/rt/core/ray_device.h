#pragma once

#include "../../../../../src/vulkan/vulkan_loader.h"


namespace warvk::rt::core {
struct Dispatch {
  PFN_vkCreateAccelerationStructureKHR create = nullptr;
  PFN_vkDestroyAccelerationStructureKHR destroy = nullptr;
  PFN_vkGetAccelerationStructureBuildSizesKHR sizes = nullptr;
  PFN_vkGetAccelerationStructureDeviceAddressKHR address = nullptr;
  PFN_vkCmdCopyAccelerationStructureKHR copy=nullptr;
  PFN_vkCmdWriteAccelerationStructuresPropertiesKHR writeSizes=nullptr;
  PFN_vkCmdBuildAccelerationStructuresKHR build = nullptr;
};

// Exists only for an explicitly requested logical device with a complete bundle.
struct RayDevice {
  Dispatch dispatch;
  dxvk::Rc<dxvk::vk::DeviceFn> vk;
  VkPhysicalDeviceMemoryProperties memory;
  uint64_t maxPrimitives, maxInstances;
  uint32_t maxStorageRange=0;
  bool indexedMaterials=false,directMaterials=false;
  uint32_t scratchAlignment;
  uint32_t timestampBits;
  float timestampPeriod;
  bool measure;
};


}
