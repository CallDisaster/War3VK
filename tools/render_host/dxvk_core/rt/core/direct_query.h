#pragma once
#include "triangle_scene.h"
namespace warvk::rt::core {
struct AreaFire { std::array<float,4> position,color,parameters; };
struct DirectFrame { std::array<float,4> sun,eye,altitude,tint,reference; std::array<AreaFire,4> fires; std::array<float,4> integrator,scales,keyTint{1,1,1,0},fillTint{1,1,1,0},coverageSettings{}; };
struct DirectTargets { std::array<VkImageView,6> surface,coverage; std::array<VkImageView,3> irradiance; VkImageView output,filtered,audit,transmittance,cloudDisc,environment,importance; uint32_t width,height; bool exportTerms=false,parallelCoverage=false,beamCarriesHorizon=false; };
class DirectQuery final : public GpuUse {
public:
  DirectQuery(dxvk::Rc<TriangleScene>,const DirectTargets&,dxvk::Rc<GpuUse> imageLifetime);
  ~DirectQuery();
  const void* termData() const {return useFilter?filteredTerms.mapped:terms.mapped;}
  std::array<float,4> referenceAfterCapture() const;
  void record(Recording&,const DirectFrame&);
private:
  dxvk::Rc<TriangleScene> scene;
  dxvk::Rc<GpuUse> retained;
  DirectTargets targets;
  bool useFilter=false;
  Buffer lights,referenceResult,terms,filteredTerms;
  Object<VkSampler> sampler,environmentSampler;
  Object<VkDescriptorSetLayout> layout;
  Object<VkPipelineLayout> pipeLayout;
  Object<VkShaderModule> shader;
  Object<VkPipeline> pipe,filter;
  Object<VkDescriptorPool> pool;
  VkDescriptorSet set=VK_NULL_HANDLE;
};
}
