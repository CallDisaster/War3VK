#pragma once
#include "query_resources.h"
namespace warvk::rt::core {
struct Structure {
  Buffer storage;
  Object<VkAccelerationStructureKHR> handle;
  VkAccelerationStructureBuildGeometryInfoKHR build{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
  VkAccelerationStructureGeometryKHR geometry{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
  VkAccelerationStructureBuildRangeInfoKHR range{};
  VkDeviceSize scratchBytes = 0, updateScratchBytes = 0;
  VkDeviceAddress init(const RayDevice& d, Ledger* ledger, VkAccelerationStructureTypeKHR type, uint32_t primitives, bool updatable=false,bool compact=false) {
    Kind kind = type == VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR ? Kind::tlas : Kind::blas;
    build.type = type;
    build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    if (updatable) build.flags |= VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR;
    if(compact) build.flags|=VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_COMPACTION_BIT_KHR;
    build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    build.geometryCount = 1;
    build.pGeometries = &geometry;
    range.primitiveCount = primitives;
    VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    d.dispatch.sizes(d.vk->device(), VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &build, &primitives, &sizes);
    scratchBytes = sizes.buildScratchSize;
    updateScratchBytes = sizes.updateScratchSize;
    if (ledger) ledger->byKind[size_t(kind)].buildScratchBytes += scratchBytes;
    return allocate(d,ledger,kind,type,sizes.accelerationStructureSize);
  }
  VkDeviceAddress allocate(const RayDevice& d,Ledger* ledger,Kind kind,VkAccelerationStructureTypeKHR type,VkDeviceSize size){
    auto dev=d.vk->device();
    storage.init(d,ledger,kind,size,VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
      VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,false);
    VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
    ci.buffer = storage.buffer.value;
    ci.size = size;
    ci.type = type;
    handle.init(d,ledger,kind,d.dispatch.destroy);
    check(d.dispatch.create(dev,&ci,handle.allocator(),&handle.value),"create acceleration structure");
    handle.created();
    build.dstAccelerationStructure = handle.value;
    VkAccelerationStructureDeviceAddressInfoKHR addr{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
    addr.accelerationStructure = handle.value;
    auto result = d.dispatch.address(dev,&addr);
    if (!result) throw std::runtime_error("zero acceleration structure address");
    return result;
  }
};
}
