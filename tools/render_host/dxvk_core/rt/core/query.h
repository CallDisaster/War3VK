#pragma once

#include "ray_device.h"
#include "scene.h"
#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace warvk::rt::core {

struct Sample {
  std::vector<Hit> hits;
  std::array<double,3> cpuMs{}, gpuMs{}; // BLAS, TLAS, dispatch
  bool measured = false, gpuAvailable = false;
};
class GpuUse : public dxvk::RcObject {
public:
  virtual ~GpuUse() = default;
};
class Recording {
public:
  virtual VkCommandBuffer begin(dxvk::Rc<GpuUse> lifetime) = 0;
  virtual void dispatch(uint32_t x,uint32_t y=1) = 0;
  virtual void restore() = 0;
protected:
  ~Recording() = default;
};
class Accounting;
class QueryTicket : public dxvk::RcObject {
public:
  virtual ~QueryTicket() = default;
  virtual bool retired() const = 0;
  // Only after successful GPU completion and command-list retirement.
  virtual Sample read() const = 0;
};
class Accounting {
public:
  virtual ~Accounting() = default;
  virtual std::string json() const = 0;
  virtual uint64_t liveHandles() const = 0;
  virtual uint64_t liveDeviceBytes() const = 0;
  virtual uint64_t peakDeviceBytes() const = 0;
};
std::shared_ptr<Accounting> makeAccounting();
// The caller owns submission. Recording and device must belong to the same logical device.
dxvk::Rc<QueryTicket> recordQuery(const RayDevice& device, Recording& recording,
  const Scene& scene, const std::vector<Ray>& rays, const std::shared_ptr<Accounting>& accounting);
}
