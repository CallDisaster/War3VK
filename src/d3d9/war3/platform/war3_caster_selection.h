// war3_caster_selection.h - which shadows a frame gives up when it has too many
//
// The renderer takes a limited number of casters a frame. What came after the
// limit used to be left out in the order of drawing, and a shadow map that
// misses a caster is not shown at all: one draw too many, and every shadow of
// the picture was gone. Instead the frame gives up the shadows that are
// smallest on the screen, those of the farthest and smallest objects, and as
// few of them as it can. Below the limit nothing is left out.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace dxvk::war3::proxy {

class CasterSelection {
public:
  // `size` is the caster's radius over its distance from the eye; 0 for one
  // that must stay (the ground, or nothing is known about it).
  bool keeps(float size, uint64_t bytes) {
    const uint32_t s = step(size);
    ++m_records[s];
    m_bytes[s] += bytes;
    return s >= m_from;
  }

  void beginFrame() {
    m_records = {};
    m_bytes = {};
  }

  // What this frame asked for, kept or not, decides what the next one keeps.
  // Going back takes more room than giving up, or the edge would flicker.
  void endFrame(uint32_t recordLimit, uint64_t byteLimit) {
    const uint32_t enough = lowest(double(recordLimit) * 0.95, double(byteLimit) * 0.95);
    const uint32_t roomy = lowest(double(recordLimit) * 0.80, double(byteLimit) * 0.80);
    if (enough > m_from)
      m_from = std::min(roomy, Steps - 1u);
    else if (roomy < m_from)
      m_from = roomy;
  }

  void reset() { *this = {}; }
  // The smallest size that still casts; 0 when all do.
  float smallest() const { return m_from ? std::exp2(float(m_from) / PerOctave - Below) : 0.0f; }

private:
  static constexpr uint32_t Steps = 265;    // the last one always stays
  static constexpr float PerOctave = 24.0f; // 3 % from step to step
  static constexpr float Below = 9.0f;      // from 1/512 of the distance to twice of it

  static uint32_t step(float size) {
    if (!(size > 0.0f)) return Steps - 1u;
    const float at = (std::log2(size) + Below) * PerOctave;
    return at <= 0.0f ? 0u : at >= float(Steps - 1u) ? Steps - 1u : uint32_t(at);
  }

  // The first step from which on everything fits.
  uint32_t lowest(double records, double bytes) const {
    double r = double(m_records[Steps - 1u]), b = double(m_bytes[Steps - 1u]);
    uint32_t s = Steps - 1u;
    while (s > 0u) {
      r += double(m_records[s - 1u]);
      b += double(m_bytes[s - 1u]);
      if (r > records || b > bytes) break;
      --s;
    }
    return s;
  }

  std::array<uint32_t, Steps> m_records{};
  std::array<uint64_t, Steps> m_bytes{};
  uint32_t m_from = 0;
};

} // namespace dxvk::war3::proxy
