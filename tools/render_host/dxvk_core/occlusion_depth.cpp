#include "occlusion_depth.h"

#include "../../../src/dxvk/dxvk_access.h"
#include "../../../src/dxvk/dxvk_cmdlist.h"
#include "../../../src/dxvk/dxvk_util.h"

#include <war3_occlusion_depth.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace warvk::host::dxvkcore {
using namespace dxvk;

namespace {
struct Push {
  int32_t viewport[4];
  uint32_t grid[2];
  float minZ, inverseRange, scale, offset;
  float plane[3];
  uint32_t water;
};
static_assert(sizeof(Push) == 56u);

constexpr VkDeviceSize GridBytes = 2u * occlusion::GridCells * sizeof(float);
constexpr size_t SeenThroughMax = 16384u;
} // namespace

OcclusionDepth::~OcclusionDepth() {
  if (m_pipeline != VK_NULL_HANDLE)
    m_device->vkd()->vkDestroyPipeline(m_device->vkd()->device(), m_pipeline, nullptr);
}

bool OcclusionDepth::wanted() {
  // The game makes the block before its first device; one that is not there
  // after a while belongs to a game without it.
  if (m_failed)
    return false;
  if (!m_writer.open(m_gamePid)) {
    if (++m_openTries == 600u)
      m_failed = true;
    return false;
  }
  return m_writer.wanted();
}

bool OcclusionDepth::prepare() {
  if (m_pipeline != VK_NULL_HANDLE)
    return true;
  if (m_failed)
    return false;
  try {
    const std::array<DxvkDescriptorSetLayoutBinding, 3> bindings = {{
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1u, VK_SHADER_STAGE_COMPUTE_BIT},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_COMPUTE_BIT},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1u, VK_SHADER_STAGE_COMPUTE_BIT},
    }};
    m_layout = m_device->createBuiltInPipelineLayout(0u, VK_SHADER_STAGE_COMPUTE_BIT, sizeof(Push), bindings.size(),
        bindings.data());
    m_pipeline = m_device->createBuiltInComputePipeline(m_layout, util::DxvkBuiltInShaderStage(war3_occlusion_depth, nullptr));
  } catch (const DxvkError& error) {
    std::fprintf(stderr, "D3D9 occlusion depth: %s\n", error.message().c_str());
  }
  // Without the pass the game draws everything, as before.
  m_failed = m_pipeline == VK_NULL_HANDLE;
  return !m_failed;
}

void OcclusionDepth::beginScene() {
  m_seenThrough.clear();
  m_unknown = false;
  m_collecting = wanted();
}

void OcclusionDepth::seeThrough(const occlusion::Box& box) {
  if (m_seenThrough.size() < SeenThroughMax)
    m_seenThrough.push_back(box);
  else
    m_unknown = true;
}

void OcclusionDepth::recordAttachment(const Rc<DxvkCommandList>& list, const Rc<DxvkImageView>& depth,
    const War3WorldCameraState& camera, const Facts& facts) {
  if (m_collecting && !m_unknown && camera.valid && copyDepth(list, depth))
    record(list, m_copy, camera, facts);
}

bool OcclusionDepth::copyDepth(const Rc<DxvkCommandList>& list, const Rc<DxvkImageView>& depth) {
  if (depth->image()->info().sampleCount != VK_SAMPLE_COUNT_1_BIT)
    return false;
  const VkExtent3D extent = depth->mipLevelExtent(0u);
  if (!m_copy || m_copy->mipLevelExtent(0u).width != extent.width || m_copy->mipLevelExtent(0u).height != extent.height) {
    m_copy = nullptr;
    DxvkImageCreateInfo info = {};
    info.type = VK_IMAGE_TYPE_2D;
    info.format = depth->image()->info().format;
    info.sampleCount = VK_SAMPLE_COUNT_1_BIT;
    info.extent = {extent.width, extent.height, 1u};
    info.numLayers = info.mipLevels = 1u;
    info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    info.stages = VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    info.access = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
    info.layout = VK_IMAGE_LAYOUT_GENERAL;
    info.debugName = "WarVK occlusion depth";
    DxvkImageViewKey key;
    key.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    key.format = info.format;
    key.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
    key.aspects = VK_IMAGE_ASPECT_DEPTH_BIT;
    key.layout = VK_IMAGE_LAYOUT_GENERAL;
    key.mipCount = key.layerCount = 1u;
    try {
      m_copy = m_device->createImage(info, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)->createView(key);
    } catch (const DxvkError& error) {
      std::fprintf(stderr, "D3D9 occlusion depth copy: %s\n", error.message().c_str());
      m_failed = true;
      return false;
    }
  }
  // Whole and new each time: what the copy held before does not matter.
  const auto source = depth->imageSubresources(), target = m_copy->imageSubresources();
  std::array<VkImageMemoryBarrier2, 2> barriers = {};
  for (auto& barrier : barriers)
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
  const VkImageLayout layout = depth->image()->queryLayout(source);
  barriers[0].image = depth->image()->handle();
  barriers[0].subresourceRange = source;
  barriers[0].srcStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
  barriers[0].srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  barriers[0].dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  barriers[0].dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
  barriers[0].oldLayout = layout;
  barriers[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  barriers[1].image = m_copy->image()->handle();
  barriers[1].subresourceRange = target;
  barriers[1].srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  barriers[1].dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  barriers[1].dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  barriers[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  barriers[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  VkDependencyInfo dependency = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dependency.imageMemoryBarrierCount = uint32_t(barriers.size());
  dependency.pImageMemoryBarriers = barriers.data();
  list->cmdPipelineBarrier(DxvkCmdBuffer::ExecBuffer, &dependency);

  VkImageCopy2 region = {VK_STRUCTURE_TYPE_IMAGE_COPY_2};
  region.srcSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, source.baseMipLevel, source.baseArrayLayer, 1u};
  region.dstSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 0u, 1u};
  region.extent = {extent.width, extent.height, 1u};
  VkCopyImageInfo2 copy = {VK_STRUCTURE_TYPE_COPY_IMAGE_INFO_2};
  copy.srcImage = depth->image()->handle();
  copy.srcImageLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  copy.dstImage = m_copy->image()->handle();
  copy.dstImageLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  copy.regionCount = 1u;
  copy.pRegions = &region;
  list->cmdCopyImage(DxvkCmdBuffer::ExecBuffer, &copy);

  barriers[0].srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  barriers[0].srcAccessMask = 0u;
  barriers[0].dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
  barriers[0].dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  barriers[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  barriers[0].newLayout = layout;
  barriers[1].srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  barriers[1].srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  barriers[1].dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  barriers[1].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  barriers[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  barriers[1].newLayout = VK_IMAGE_LAYOUT_GENERAL;
  list->cmdPipelineBarrier(DxvkCmdBuffer::ExecBuffer, &dependency);
  list->track(depth->image(), DxvkAccess::Read);
  list->track(m_copy->image(), DxvkAccess::Write);
  return true;
}

void OcclusionDepth::record(const Rc<DxvkCommandList>& list, const Rc<DxvkImageView>& depth,
    const War3WorldCameraState& camera, const Facts& facts) {
  // Once for a scene. A frame that lent its camera from an older one has the
  // number of that one, and its depth is not that camera's.
  const bool wanted = m_collecting && !m_unknown && facts.gameFrame != m_lastFrame;
  m_collecting = false;
  m_lastFrame = facts.gameFrame;
  if (!wanted)
    return;
  const auto& viewport = camera.viewport;
  const VkExtent3D extent = depth->mipLevelExtent(0u);
  const auto& projection = camera.proj;
  const float side = projection[2][3]; // clip w = side * view z
  if (!camera.valid || depth->image()->info().sampleCount != VK_SAMPLE_COUNT_1_BIT || viewport.Width < 64u ||
      viewport.Height < 64u || uint64_t(viewport.X) + viewport.Width > extent.width ||
      uint64_t(viewport.Y) + viewport.Height > extent.height || !(viewport.MaxZ > viewport.MinZ) ||
      std::abs(std::abs(side) - 1.0f) > 1.0e-3f || std::abs(projection[3][3]) > 1.0e-3f || !prepare())
    return;
  Slot& slot = m_slots[m_order % m_slots.size()];
  if (slot.pending || (slot.buffer && slot.buffer->isInUse(DxvkAccess::Read)))
    return; // still under way: this frame gives no grid
  if (!slot.buffer) {
    DxvkBufferCreateInfo info = {};
    info.size = GridBytes;
    info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    info.stages = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_HOST_BIT;
    info.access = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_HOST_READ_BIT;
    info.debugName = "WarVK occlusion grid";
    slot.buffer = m_device->createBuffer(info, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    if (!slot.buffer || !slot.buffer->mapPtr(0u)) {
      slot.buffer = nullptr;
      m_failed = true;
      return;
    }
  }

  occlusion::Picture& picture = slot.picture;
  picture = {};
  picture.frame = facts.gameFrame;
  picture.width = occlusion::GridWidth;
  picture.height = std::clamp(uint32_t(std::lround(double(occlusion::GridWidth) * viewport.Height / viewport.Width)),
      9u, occlusion::GridMaxHeight);
  picture.mirror = facts.mirror ? 1u : 0u;
  picture.mirrorHeight = facts.mirrorHeight;
  std::copy(facts.light.begin(), facts.light.end(), picture.light);
  for (int i = 0; i < 16; ++i)
    picture.viewProj[i] = camera.viewProj[size_t(i / 4)][size_t(i % 4)];

  Push push = {};
  push.viewport[0] = int32_t(viewport.X);
  push.viewport[1] = int32_t(viewport.Y);
  push.viewport[2] = int32_t(viewport.Width);
  push.viewport[3] = int32_t(viewport.Height);
  push.grid[0] = picture.width;
  push.grid[1] = picture.height;
  push.minZ = viewport.MinZ;
  push.inverseRange = 1.0f / (viewport.MaxZ - viewport.MinZ);
  // z = (view z * p22 + p32) / w and view z = side * w.
  push.scale = projection[3][2];
  push.offset = side * projection[2][2];

  // The mirrored picture has half the size of this one, rounded up.
  Rc<DxvkImageView> mirror = facts.mirror ? facts.mirrorDepth : nullptr;
  if (mirror) {
    const VkExtent3D half = mirror->mipLevelExtent(0u);
    if (half.width == (extent.width + 1u) / 2u && half.height == (extent.height + 1u) / 2u &&
        occlusion::PlaneInverseW(picture.viewProj, facts.mirrorHeight, push.plane)) {
      picture.mirror = 2u;
      push.water = occlusion::GridCells;
    } else {
      mirror = nullptr;
    }
  }
  VkImageMemoryBarrier2 mirrored = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  VkDependencyInfo handover = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  handover.imageMemoryBarrierCount = 1u;
  handover.pImageMemoryBarriers = &mirrored;
  if (mirror) {
    mirrored.image = mirror->image()->handle();
    mirrored.subresourceRange = mirror->imageSubresources();
    mirrored.srcStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    mirrored.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    mirrored.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mirrored.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    mirrored.oldLayout = mirror->image()->queryLayout(mirrored.subresourceRange);
    mirrored.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    list->cmdPipelineBarrier(DxvkCmdBuffer::ExecBuffer, &handover);
  }

  std::array<DxvkDescriptorWrite, 3> descriptors = {};
  descriptors[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  descriptors[0].descriptor = depth->getDescriptor();
  descriptors[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  descriptors[1].buffer = slot.buffer->getSliceInfo();
  descriptors[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  descriptors[2].descriptor = (mirror ? mirror : depth)->getDescriptor();
  list->cmdBindPipeline(DxvkCmdBuffer::ExecBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeline);
  list->bindResources(DxvkCmdBuffer::ExecBuffer, m_layout, descriptors.size(), descriptors.data(), sizeof(push), &push);
  list->cmdDispatch(DxvkCmdBuffer::ExecBuffer, (picture.width + 7u) / 8u, (picture.height + 7u) / 8u, 1u);

  VkMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
  barrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  barrier.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
  barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
  barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
  VkDependencyInfo dependency = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dependency.memoryBarrierCount = 1u;
  dependency.pMemoryBarriers = &barrier;
  list->cmdPipelineBarrier(DxvkCmdBuffer::ExecBuffer, &dependency);
  list->track(depth->image(), DxvkAccess::Read);
  if (mirror) {
    // Back to where the context left it; it draws the next one after this.
    std::swap(mirrored.srcStageMask, mirrored.dstStageMask);
    mirrored.srcAccessMask = 0u;
    mirrored.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
        VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    std::swap(mirrored.oldLayout, mirrored.newLayout);
    list->cmdPipelineBarrier(DxvkCmdBuffer::ExecBuffer, &handover);
    list->track(mirror->image(), DxvkAccess::Read);
  }
  list->track(slot.buffer, DxvkAccess::Write);
  slot.open.clear();
  slot.openWater.clear();
  for (const occlusion::Box& box : m_seenThrough) {
    occlusion::Cells at;
    if (occlusion::CellsOf(picture, box, at))
      slot.open.push_back(at);
    if (picture.mirror == 2u && box.high[2] > picture.mirrorHeight) {
      occlusion::Box image = box;
      image.low[2] = 2.0f * picture.mirrorHeight - box.high[2];
      image.high[2] = 2.0f * picture.mirrorHeight - std::max(box.low[2], picture.mirrorHeight);
      if (occlusion::CellsOf(picture, image, at))
        slot.openWater.push_back(at);
    }
  }
  slot.order = ++m_order;
  slot.pending = true;
}

void OcclusionDepth::publish() {
  Slot* newest = nullptr;
  for (Slot& slot : m_slots) {
    if (!slot.pending || slot.buffer->isInUse(DxvkAccess::Read))
      continue;
    slot.pending = false;
    if (!newest || slot.order > newest->order)
      newest = &slot;
  }
  if (newest) {
    float* cells = static_cast<float*>(newest->buffer->mapPtr(0u));
    for (const occlusion::Cells& at : newest->open)
      occlusion::OpenCells(newest->picture, at, cells, false);
    for (const occlusion::Cells& at : newest->openWater)
      occlusion::OpenCells(newest->picture, at, cells + occlusion::GridCells, true);
    m_writer.write(newest->picture, cells, cells + occlusion::GridCells);
  }
}

} // namespace warvk::host::dxvkcore
