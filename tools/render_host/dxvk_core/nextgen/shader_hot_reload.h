#pragma once
#include "nextgen_config.h"
#include "../../../../src/dxvk/dxvk_device.h"
#include "../../../../src/dxvk/dxvk_shader_spirv.h"

namespace warvk::cinema {
struct ShaderInterface {
  VkShaderStageFlagBits stage{};
  bool samplerHeap=false;
  std::vector<dxvk::DxvkBindingInfo> bindings;
  std::string signature;
};
ShaderInterface reflectShader(const uint32_t* words, size_t count, bool signatureOnly=false);
class ShaderLibrary {
public:
  explicit ShaderLibrary(dxvk::Rc<dxvk::DxvkDevice> device) : m_device(std::move(device)) {}
  dxvk::Rc<dxvk::DxvkShader> get(const char* name, const uint32_t* code, size_t words);
  using WaterFactory=std::function<dxvk::Rc<dxvk::DxvkShader>(const uint32_t*,size_t)>;
  dxvk::Rc<dxvk::DxvkShader> getWater(const uint32_t* code,size_t words,WaterFactory factory);
  void poll(const Config& config);
  uint64_t revision() const { return m_revision; }
private:
  struct Entry { dxvk::Rc<dxvk::DxvkShader> shader; std::string signature; fs::file_time_type stamp{}; WaterFactory water; };
  dxvk::Rc<dxvk::DxvkShader> create(const char* name,const uint32_t* code,size_t count,const ShaderInterface& layout);
  dxvk::Rc<dxvk::DxvkDevice> m_device;
  std::map<std::string,Entry> shaders;
  Clock::time_point next{};
  std::map<fs::path,fs::file_time_type> includes;
  uint64_t m_revision = 0;
};
}
