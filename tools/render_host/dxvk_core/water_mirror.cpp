#include "water_mirror.h"

namespace warvk::host::dxvkcore {
using namespace dxvk;

namespace {
Rc<DxvkImage> createTarget(const Rc<DxvkDevice>& device, VkFormat format, bool depth, uint32_t width, uint32_t height,
                           const char* name) {
  DxvkImageCreateInfo info;
  info.type = VK_IMAGE_TYPE_2D;
  info.format = format;
  info.sampleCount = VK_SAMPLE_COUNT_1_BIT;
  info.extent = {width, height, 1};
  info.numLayers = info.mipLevels = 1;
  // initImage clears with a transfer.
  info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
      (depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
  info.stages = VK_PIPELINE_STAGE_TRANSFER_BIT;
  info.stages |= depth ? VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT |
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
                      : VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
  info.access = VK_ACCESS_TRANSFER_WRITE_BIT;
  info.access |= depth ? VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                             VK_ACCESS_SHADER_READ_BIT
                      : VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
  info.layout = VK_IMAGE_LAYOUT_GENERAL;
  info.debugName = name;
  return device->createImage(info, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
}

Rc<DxvkImageView> createView(const Rc<DxvkImage>& image, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                             VkImageViewType type = VK_IMAGE_VIEW_TYPE_2D) {
  DxvkImageViewKey key;
  key.viewType = type;
  key.format = image->info().format;
  key.usage = usage;
  key.aspects = aspect;
  key.layout = VK_IMAGE_LAYOUT_GENERAL;
  key.mipCount = key.layerCount = 1;
  return image->createView(key);
}
}

bool WaterMirror::bindTargets(const Rc<DxvkDevice>& device, const Rc<DxvkContext>& ctx, uint32_t width, uint32_t height) {
  width = (width + 1) / 2;
  height = (height + 1) / 2;
  if (m_width != width || m_height != height) {
    m_color = m_sampled = m_depth = m_depthSampled = nullptr;
    m_drawn = false;
    m_width = width;
    m_height = height;
    try {
      const auto color = createTarget(device, VK_FORMAT_B8G8R8A8_UNORM, false, width, height, "War3 water mirror colour");
      const auto depth = createTarget(device, VK_FORMAT_D32_SFLOAT, true, width, height, "War3 water mirror depth");
      auto target = createView(color, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
      auto sampled = createView(color, VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
      auto depthTarget = createView(depth, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
      auto depthSampled = createView(depth, VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT,
                                     VK_IMAGE_VIEW_TYPE_2D_ARRAY);
      ctx->initImage(color, VK_IMAGE_LAYOUT_UNDEFINED);
      ctx->initImage(depth, VK_IMAGE_LAYOUT_UNDEFINED);
      m_color = std::move(target);
      m_sampled = std::move(sampled);
      m_depth = std::move(depthTarget);
      m_depthSampled = std::move(depthSampled);
    } catch (const DxvkError&) { }
  }
  if (!m_color)
    return false;
  DxvkRenderTargets targets{};
  targets.color[0].view = m_color;
  targets.depth.view = m_depth;
  ctx->bindRenderTargets(std::move(targets), 0);
  if (m_drawn)
    return true;
  m_drawn = true;
  VkClearValue empty{}, farthest{};
  empty.color.float32[3] = 1.0f;
  farthest.depthStencil.depth = 1.0f;
  ctx->clearRenderTarget(m_color, VK_IMAGE_ASPECT_COLOR_BIT, empty, 0);
  ctx->clearRenderTarget(m_depth, VK_IMAGE_ASPECT_DEPTH_BIT, farthest, 0);
  return true;
}

void WaterMirror::resetTargets() {
  m_color = m_sampled = m_depth = m_depthSampled = nullptr;
  m_width = m_height = 0;
  m_drawn = false;
  plane.clear();
}

void WaterMirror::mirrorView(D3DMATRIX& view, float height) {
  // world -> (x, y, 2 height - z) -> view.
  for (int c = 0; c < 4; ++c) {
    view.m[3][c] += 2.0f * height * view.m[2][c];
    view.m[2][c] = -view.m[2][c];
  }
}

void WaterMirror::mirrorState(DxvkRasterizerState& raster, DxvkBlendMode& blend) {
  // The game's camera never looks up at a model, so many have no faces for
  // that: from below a tree's crown is the inside of its cones.
  raster.setCullMode(VK_CULL_MODE_NONE);
  if (!blend.blendEnable()) {
    // A solid model leaves nothing of the water, whatever its texture's alpha.
    blend.setBlendEnable(true);
    blend.setColorOp(VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD);
    blend.setAlphaOp(VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD);
  } else if (blend.colorSrcFactor() == VK_BLEND_FACTOR_SRC_ALPHA &&
             blend.colorDstFactor() == VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA && blend.colorBlendOp() == VK_BLEND_OP_ADD) {
    blend.setAlphaOp(VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD);
  } else {
    // Light added to a model, or a tint of it: the cover stays as it is.
    blend.setAlphaOp(VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD);
  }
  blend.setWriteMask(blend.writeMask() | VK_COLOR_COMPONENT_A_BIT);
  blend.normalize();
}

void WaterMirror::scale(DxvkViewport& viewport) {
  auto& v = viewport.viewport;
  v.x *= 0.5f;
  v.y *= 0.5f;
  v.width *= 0.5f;
  v.height *= 0.5f;
  auto& s = viewport.scissor;
  const auto half = [](int32_t& offset, uint32_t& extent) {
    if (!extent)
      return;
    const int32_t end = (offset + int32_t(extent) + 1) / 2;
    offset /= 2;
    extent = uint32_t(end - offset);
  };
  half(s.offset.x, s.extent.width);
  half(s.offset.y, s.extent.height);
}

}
