#pragma once
#include "shader_hot_reload.h"
#include "../../../../src/dxvk/dxvk_context.h"
namespace warvk::cinema {
using namespace dxvk;
constexpr VkShaderStageFlags CinemaStages=VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_COMPUTE_BIT;
struct Image {
  Rc<DxvkImage> image;
  Rc<DxvkImageView> sampled,storage,target;
};
class CinemaGpu {
public:
  CinemaGpu(const Rc<DxvkDevice>& d,const Rc<DxvkContext>& c) : device(d),ctx(c),shaders(d) {}
  Image image(VkExtent3D extent,VkFormat format,VkImageUsageFlags extra=0,bool stable=false,uint32_t levels=1);
  void sample(uint32_t slot,const Rc<DxvkImageView>& view);
  void store(uint32_t slot,const Image& image);
  void uniform(uint32_t slot,const void* bytes,uint32_t size);
  Rc<DxvkBuffer> buffer(const void* data,size_t size,VkBufferUsageFlags usage);
  bool traceSnapshots=false;
  void afterExternalWrites(VkPipelineStageFlags2 stages = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                           VkAccessFlags2 access = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT);
  void snapshot(Image& dst,const Rc<DxvkImage>& src);
  void target(const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth={},bool reverse=false);
  // blend: optional blend state for the target; default overwrites.
  void fullscreen(const Rc<DxvkShader>& frag,const Rc<DxvkImageView>& out,const DxvkBlendMode* blend=nullptr);
  void dispatch(const Rc<DxvkShader>& shader,VkExtent3D groups);
  void sampler();
  uint16_t linearSamplerIndex() const { return linear->getDescriptor().samplerIndex; }
  // For model materials: mip levels, anisotropy, and UVs past 0..1 tile mirrored. Inside
  // 0..1 it reads as sampler() does, so the sky tables bound beside the materials are safe.
  void materialSampler();
  Rc<DxvkDevice> device;
  Rc<DxvkContext> ctx;
  ShaderLibrary shaders;
  Image sceneColor,sceneDepth;
private:
  Rc<DxvkSampler> linear,material;
  std::array<Rc<DxvkBuffer>,5> buffers;
};
}
