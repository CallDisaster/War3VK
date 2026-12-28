#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dxvk::war3::render {

// The still water a picture of mirrored models is made for: the height most of
// the water in view has, and where that water lies. Both come from the frame
// before (the models are drawn before the water), one frame late at the edge
// of a moving view.
class WaterMirrorPlane {
public:
  static constexpr float CellSize = 128.0f; // one tile of the game's water
  static constexpr int GridCells = 512;     // the largest map is 480 tiles wide
  // Water this far from the plane still shows its picture (the shader fades
  // it out over the same distance).
  static constexpr float Level = 6.0f;
  // A picture holds one level. While the view moves from one to another, the
  // reflection goes out before it comes back on the other: seconds each way.
  static constexpr float FadeSeconds = 0.2f;

  WaterMirrorPlane() : m_grid(size_t(GridCells) * GridCells / 64) { }

  // A frame begins, `seconds` after the last one: the water collected during
  // that becomes current.
  void begin(float seconds = 0.0f) {
    for (const Cell& cell : m_cells)
      if (cell.index >= 0)
        m_grid[size_t(cell.index) / 64] = 0;
    m_cells.swap(m_next);
    m_next.clear();
    choose(std::clamp(seconds, 0.0f, 0.1f) / FadeSeconds);
    if (m_valid)
      for (const Cell& cell : m_cells)
        if (cell.index >= 0 && std::abs(cell.z - m_height) <= Level)
          m_grid[size_t(cell.index) / 64] |= uint64_t(1) << (cell.index % 64);
  }

  // One tile of water: its four corners, x y z at `stride` bytes.
  void add(const uint8_t* corners, size_t stride) {
    float low = INFINITY, high = -INFINITY, x = 0.0f, y = 0.0f;
    for (int i = 0; i < 4; ++i) {
      float p[3];
      std::copy_n(corners + size_t(i) * stride, sizeof(p), reinterpret_cast<uint8_t*>(p));
      if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]))
        return;
      x += 0.25f * p[0];
      y += 0.25f * p[1];
      low = std::min(low, p[2]);
      high = std::max(high, p[2]);
    }
    // A tile between two levels slopes: nothing in it is at one height.
    if (high - low <= Level)
      m_next.push_back({indexOf(x, y), 0.5f * (low + high)});
  }

  void clear() {
    begin();
    begin();
  }

  bool valid() const { return m_valid; }
  float height() const { return m_height; }
  // How much of the reflection to show, 0 to 1.
  float strength() const { return m_strength; }

  // Whether anything of a box in the world is seen in the water from `eye`.
  // A point at height h above the water shows where the line from the eye to
  // its mirror image meets the plane: h / (eye height + h) of the way back.
  bool shows(const std::array<float, 3>& low, const std::array<float, 3>& high,
             const std::array<float, 3>& eye) const {
    if (!m_valid || !(high[2] > m_height) || !(eye[2] > m_height))
      return false;
    const float rise = high[2] - m_height;
    const float share = rise / (eye[2] - m_height + rise);
    int from[2], to[2];
    for (int a = 0; a < 2; ++a) {
      if (!std::isfinite(low[a]) || !std::isfinite(high[a]) || !std::isfinite(eye[a]))
        return false;
      // The waves move the picture a little: half a tile around it.
      const float lo = std::min(low[a], low[a] + (eye[a] - low[a]) * share) - 0.5f * CellSize;
      const float hi = std::max(high[a], high[a] + (eye[a] - high[a]) * share) + 0.5f * CellSize;
      from[a] = cellOf(lo);
      to[a] = cellOf(hi);
    }
    if (from[0] > to[0] || from[1] > to[1])
      return false;
    if ((to[0] - from[0]) > 64 || (to[1] - from[1]) > 64)
      return true;
    for (int y = from[1]; y <= to[1]; ++y)
      for (int x = from[0]; x <= to[0]; ++x) {
        const size_t i = size_t(y) * GridCells + size_t(x);
        if (m_grid[i / 64] >> (i % 64) & 1u)
          return true;
      }
    return false;
  }

private:
  struct Cell { int index; float z; };

  static int cellOf(float v) {
    return std::clamp(int(std::floor(v / CellSize)) + GridCells / 2, 0, GridCells - 1);
  }
  static int indexOf(float x, float y) {
    const float reach = CellSize * (GridCells / 2);
    if (!(std::abs(x) < reach) || !(std::abs(y) < reach))
      return -1;
    return cellOf(y) * GridCells + cellOf(x);
  }

  // The height with the most tiles in view. The current one stays until
  // another has half as many again, so the picture does not go to and fro
  // while two levels are about equal. It then fades out, and the other in.
  // With none of its water left in view there is nothing to fade.
  void choose(float step) {
    struct Group { float z; uint32_t count; };
    std::array<Group, 16> groups{};
    size_t used = 0;
    uint32_t current = 0;
    for (const Cell& cell : m_cells) {
      if (m_valid && std::abs(cell.z - m_height) <= 1.0f)
        ++current;
      size_t g = 0;
      while (g < used && std::abs(groups[g].z - cell.z) > 1.0f)
        ++g;
      if (g == used) {
        if (used == groups.size())
          continue;
        groups[used++] = {cell.z, 0};
      }
      ++groups[g].count;
    }
    const auto best = std::max_element(groups.begin(), groups.begin() + used,
        [](const Group& a, const Group& b) { return a.count < b.count; });
    if (!used || !m_valid || !current) {
      m_valid = used != 0;
      m_height = m_valid ? best->z : 0.0f;
      m_strength = 1.0f;
      m_leaving = false;
      return;
    }
    m_leaving = best->count > (m_leaving ? current : current + current / 2);
    m_strength = std::clamp(m_leaving ? m_strength - step : m_strength + step, 0.0f, 1.0f);
    if (m_leaving && m_strength == 0.0f) {
      m_height = best->z;
      m_leaving = false;
    }
  }

  std::vector<Cell> m_cells, m_next;
  std::vector<uint64_t> m_grid;
  float m_height = 0.0f, m_strength = 1.0f;
  bool m_valid = false, m_leaving = false;
};

} // namespace dxvk::war3::render
