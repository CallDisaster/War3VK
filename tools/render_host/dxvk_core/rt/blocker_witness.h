#pragma once
#include "../d3d9_backend.h"
#include "../nextgen/nextgen_json.h"
#include <optional>

namespace warvk::rt {
// Independently authored opaque triangular card, with three distinct corners.
// Checking a single asymmetric triangle avoids ambiguity from vertex ordering,
// triangulating a quad, and the origin of a world-baked game VB.
class VertexMirror {
  using Backend = host::dxvkcore::D3D9Backend;
  std::array<std::vector<uint8_t>,Backend::BufferSlots+1> staticBytes;
  size_t allocated = 0;
  std::array<bool,Backend::BufferSlots+1> unavailable{};
public:
  const uint8_t* data(uint32_t slot,uint32_t initialized) const;
  void upload(uint32_t slot,uint32_t size,uint32_t offset,const uint8_t* data,uint32_t count);
  void erase(uint32_t slot);
};
class BlockerWitness {
  using Point = std::array<float,3>;
  using Backend = host::dxvkcore::D3D9Backend;
  std::array<Point,3> expected{};
public:
  explicit BlockerWitness(const cinema::Json& triangle);
  enum class Match { Different, Equal, Unknown };
  Match inspect(const Backend::DrawState& draw,const D3DVERTEXELEMENT9* elements,unsigned count,
      const float* world,const uint8_t* dynamicVB,uint32_t initialized,const std::vector<uint8_t>* indices) const;
  uint64_t sent=0, admitted=0, unknown=0;
};
}
