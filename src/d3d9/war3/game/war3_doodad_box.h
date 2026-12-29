// war3_doodad_box.h - the space a decoration really takes (1.27a records)
//
// Used where decorations are left out behind others (war3_occlusion_cull.cpp) and
// where they are kept for their shadows (war3_offscreen_shadows.cpp). The game's
// thread only.
#pragma once

#include "../core/war3_memory.h"
#include "../platform/war3_occlusion_view.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace dxvk::war3::game::doodad {
using Byte = uint8_t;
namespace occlusion = warvk::occlusion;
template<typename T> T field(const Byte* p, unsigned offset) {
  T value;
  std::memcpy(&value, p + offset, sizeof(value));
  return value;
}

// The true size of a model, from the vertices of its geometry: one model in
// nine reaches past the size it states, some by hundreds of units.
class GeometryBoxes {
public:
  void clear() { m_boxes.clear(); }

  // The union over the model's geometry, in its own space.
  bool of(const Byte* model, occlusion::Box& box) {
    const uint32_t count = field<uint32_t>(model, 0x0c);
    const Byte* const* parts = field<const Byte* const*>(model, 0x10);
    if (!count || count > 256u || !parts)
      return false;
    box = {{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
    for (uint32_t i = 0; i < count; ++i) {
      const Byte* data = parts[i] ? field<const Byte*>(parts[i], 0x0c) : nullptr;
      const occlusion::Box* one = data ? geometry(data) : nullptr;
      if (!one)
        return false;
      for (int a = 0; a < 3; ++a) {
        box.low[a] = std::min(box.low[a], one->low[a]);
        box.high[a] = std::max(box.high[a], one->high[a]);
      }
    }
    return true;
  }

private:
  using Ends = std::array<float, 6>; // the first and the last vertex
  struct Known {
    const float* vertices = nullptr;
    uint32_t count = 0;
    bool good = false;
    Ends ends = {};
    occlusion::Box box = {};
  };
  static Ends ends(const float* vertices, uint32_t count) {
    Ends e;
    std::memcpy(e.data(), vertices, 12u);
    std::memcpy(e.data() + 3, vertices + 3u * size_t(count - 1u), 12u);
    return e;
  }
  const occlusion::Box* geometry(const Byte* data) {
    const uint32_t count = field<uint32_t>(data, 0x0c);
    const float* vertices = field<const float*>(data, 0x10);
    if (!count || count > 65536u || !vertices)
      return nullptr;
    Known& known = m_boxes[data];
    // Freed memory may hold another model's geometry by now.
    if (known.vertices == vertices && known.count == count &&
        (!known.good || !std::memcmp(ends(vertices, count).data(), known.ends.data(), sizeof(Ends))))
      return known.good ? &known.box : nullptr;
    known = {};
    known.vertices = vertices;
    known.count = count;
    if (!IsReadableRangeFast(const_cast<float*>(vertices), size_t(count) * 12u))
      return nullptr;
    occlusion::Box box = {{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
    bool finite = true;
    for (uint32_t v = 0; v < count; ++v)
      for (int a = 0; a < 3; ++a) {
        const float at = vertices[3u * size_t(v) + size_t(a)];
        finite &= std::isfinite(at);
        box.low[a] = std::min(box.low[a], at);
        box.high[a] = std::max(box.high[a], at);
      }
    known.box = box;
    known.ends = ends(vertices, count);
    known.good = finite;
    return known.good ? &known.box : nullptr;
  }
  std::unordered_map<const Byte*, Known> m_boxes;
};

// Grows `box` by a box of the model, turned and moved by the record's matrix.
inline void placed(const Byte* record, const occlusion::Box& own, occlusion::Box& box) {
  for (int a = 0; a < 3; ++a) {
    float low = field<float>(record, 0x28u + 36u + 4u * unsigned(a)), high = low;
    for (int r = 0; r < 3; ++r) {
      const float m = field<float>(record, 0x28u + 12u * unsigned(r) + 4u * unsigned(a));
      const float x = m * own.low[r], y = m * own.high[r];
      low += std::min(x, y);
      high += std::max(x, y);
    }
    box.low[a] = std::min(box.low[a], low);
    box.high[a] = std::max(box.high[a], high);
  }
}

} // namespace dxvk::war3::game::doodad
