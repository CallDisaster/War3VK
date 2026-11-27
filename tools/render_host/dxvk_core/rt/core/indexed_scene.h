#pragma once
#include "query.h"
#include "indexed_geometry.h"
#include <memory>

namespace warvk::rt::core {
struct DepthSlice { VkBuffer buffer; VkDeviceSize offset; };
struct SunFrame {
  std::array<float,16> inverse;
  std::array<float,4> sun;
  std::array<float,4> depthRange;
  std::array<float,4> eye;
  uint32_t width,height;
};
struct AlphaWitness {
  std::array<float,4> origin,uvAlpha;
  std::array<uint32_t,4> ids; // mesh, triangle, candidate count, rejected
  std::array<float,4> bary; // barycentric u,v, candidate t, vertex alpha
};
constexpr uint32_t WitnessStride=191;
struct SunResults {
  std::vector<AlphaWitness> witnesses;
  std::vector<uint32_t> pixels; // bit31 sky, bit30 cutout blocked, bit29 opaque blocked, low 29 candidate count
  std::array<double,5> gpuMs{},cpuMs{}; // BLAS, TLAS, opaque rays, cutout rays, reference witnesses
  uint64_t peak,steady,buildScratch,updateScratch;
  std::string resources;
};
class IndexedQuery : public GpuUse {
public:
  static dxvk::Rc<IndexedQuery> create(const RayDevice&,const IndexedSet&,uint32_t instances,uint32_t width,uint32_t height);
  // The producer must finish the preceding ticket before replacing pose or depth.
  virtual void record(Recording&,const std::vector<PosedMesh>&,DepthSlice depth,const SunFrame&) = 0;
  virtual bool retired() const = 0;
  virtual SunResults read() = 0;
};
}
