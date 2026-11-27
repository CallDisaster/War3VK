#pragma once
#include "core/query.h"
#include "../../../../src/dxvk/dxvk_device.h"
#include <string_view>

namespace warvk::rt {
dxvk::Rc<dxvk::DxvkDevice> createRequestedDevice(dxvk::DxvkAdapter& adapter,
  std::unique_ptr<core::RayDevice>& result, bool measure, std::string_view forcedMissing = {});

class DxvkRecording final : public core::Recording {
public:
  explicit DxvkRecording(dxvk::DxvkContext& context) : context(context) { }
  VkCommandBuffer begin(dxvk::Rc<core::GpuUse> lifetime) override;
  void dispatch(uint32_t count,uint32_t y) override;
  void restore() override;
private:
  dxvk::DxvkContext& context;
  dxvk::Rc<dxvk::DxvkCommandList> list;
};
}
