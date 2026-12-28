#pragma once

#include <d3d9.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace warvk::host::dxvkcore {

// Where a picture is seen through in the wide - a web, glass, a ghost - and
// not only at its rims, as a leaf is. Counted are texels of middling alpha
// that stand among others of the kind; a soft rim is a few texels and has
// hardly any. One picture often holds many things, so the sums are kept in
// tiles of 4 x 4 texels, and a triangle asks for the part it shows.
class TextureVeil {
public:
  bool any() const { return m_everywhere || !m_sums.empty(); }
  void setEverywhere() {
    m_everywhere = true;
    m_sums.clear();
  }

  // The part between two corners, in texture coordinates; the picture repeats.
  bool seenThrough(float u0, float v0, float u1, float v1) const {
    if (m_everywhere || m_sums.empty())
      return m_everywhere;
    uint32_t across[4], down[4];
    span(u0, u1, m_width, across);
    span(v0, v1, m_height, down);
    uint64_t covered = 0, wide = 0;
    for (int y = 0; y < 4; y += 2)
      for (int x = 0; x < 4; x += 2) {
        const Sum &a = at(across[x], down[y]), &b = at(across[x + 1], down[y]);
        const Sum &c = at(across[x], down[y + 1]), &d = at(across[x + 1], down[y + 1]);
        covered += uint32_t(d.covered - b.covered - c.covered + a.covered);
        wide += uint32_t(d.wide - b.wide - c.wide + a.wide);
      }
    return wide * 3u > covered;
  }

private:
  struct Sum {
    uint32_t covered = 0; // texels that draw something
    uint32_t wide = 0;    // those seen through in the wide
  };
  const Sum& at(uint32_t x, uint32_t y) const { return m_sums[size_t(y) * (m_width + 1u) + x]; }
  // One or two stretches of tiles: from, to, from, to.
  static void span(float a, float b, uint32_t count, uint32_t out[4]) {
    out[0] = out[2] = out[3] = 0u;
    out[1] = count;
    if (!(b - a < 1.0f) || !(std::abs(a) < 1.0e6f))
      return;
    const float whole = std::floor(a);
    const uint32_t from = std::min(uint32_t((a - whole) * float(count)), count - 1u);
    const uint32_t to = std::max(uint32_t(std::ceil((b - whole) * float(count))), from + 1u);
    if (to - from >= count)
      return;
    out[0] = from;
    out[1] = std::min(to, count);
    out[3] = to > count ? to - count : 0u;
  }

  uint32_t m_width = 0, m_height = 0;
  std::vector<Sum> m_sums; // of all tiles above and left
  bool m_everywhere = false;
  friend TextureVeil MeasureVeil(uint32_t, const uint8_t*, uint32_t, uint32_t);
};

inline bool HasMiddlingAlpha(uint32_t format) {
  switch (format) {
    case D3DFMT_A8R8G8B8: case D3DFMT_A8B8G8R8: case D3DFMT_A4R4G4B4: case D3DFMT_A8L8: case D3DFMT_A8:
    case D3DFMT_DXT2: case D3DFMT_DXT3: case D3DFMT_DXT4: case D3DFMT_DXT5:
      return true;
    default:
      return false;
  }
}

// `texels` are the rows of the largest level, without gaps.
inline TextureVeil MeasureVeil(uint32_t format, const uint8_t* texels, uint32_t width, uint32_t height) {
  TextureVeil veil;
  if (!HasMiddlingAlpha(format) || !texels || !width || !height)
    return veil;
  std::vector<uint8_t> alpha(size_t(width) * height);
  const auto each = [&](uint32_t bytes, auto of) {
    for (size_t i = 0; i < alpha.size(); ++i)
      alpha[i] = of(texels + i * bytes);
  };
  switch (format) {
    case D3DFMT_A8R8G8B8: case D3DFMT_A8B8G8R8: each(4u, [](const uint8_t* p) { return p[3]; }); break;
    case D3DFMT_A4R4G4B4: each(2u, [](const uint8_t* p) { return uint8_t((p[1] >> 4) * 17u); }); break;
    case D3DFMT_A8L8: each(2u, [](const uint8_t* p) { return p[1]; }); break;
    case D3DFMT_A8: each(1u, [](const uint8_t* p) { return p[0]; }); break;
    default: { // blocks of 4 x 4, 16 bytes, the alpha in the first eight
      const bool stated = format == D3DFMT_DXT2 || format == D3DFMT_DXT3;
      const uint32_t across = (width + 3u) / 4u;
      for (uint32_t by = 0; by < (height + 3u) / 4u; ++by)
        for (uint32_t bx = 0; bx < across; ++bx) {
          const uint8_t* block = texels + (size_t(by) * across + bx) * 16u;
          uint64_t bits;
          std::memcpy(&bits, block, 8u);
          uint8_t ramp[8] = {block[0], block[1]};
          const uint32_t a = block[0], b = block[1], steps = a > b ? 7u : 5u;
          for (uint32_t i = 1; i < steps; ++i)
            ramp[i + 1u] = uint8_t((a * (steps - i) + b * i) / steps);
          if (steps == 5u)
            ramp[7] = 255u;
          for (uint32_t i = 0; i < 16u; ++i) {
            const uint32_t x = bx * 4u + i % 4u, y = by * 4u + i / 4u;
            if (x < width && y < height)
              alpha[size_t(y) * width + x] = stated ? uint8_t(((bits >> (4u * i)) & 15u) * 17u)
                  : ramp[(bits >> (16u + 3u * i)) & 7u];
          }
        }
    }
  }
  const auto middling = [](uint8_t a) { return a >= 8u && a < 230u; };
  veil.m_width = (width + 3u) / 4u;
  veil.m_height = (height + 3u) / 4u;
  const size_t across = size_t(veil.m_width) + 1u;
  veil.m_sums.resize(across * (veil.m_height + 1u));
  uint64_t covered = 0, wide = 0;
  for (uint32_t y = 0; y < height; ++y) {
    const uint8_t* row = alpha.data() + size_t(y) * width;
    const uint8_t* above = y ? row - width : row;
    const uint8_t* below = y + 1u < height ? row + width : row;
    auto* sums = &veil.m_sums[(size_t(y) / 4u + 1u) * across + 1u];
    for (uint32_t x = 0; x < width; ++x) {
      if (row[x] < 8u)
        continue;
      ++covered;
      ++sums[x / 4u].covered;
      if (middling(row[x]) && middling(above[x]) && middling(below[x]) && middling(row[x ? x - 1u : 0u]) &&
          middling(row[std::min(x + 1u, width - 1u)])) {
        ++wide;
        ++sums[x / 4u].wide;
      }
    }
  }
  if (wide * 200u <= covered) {
    veil.m_sums = {};
    return veil;
  }
  for (size_t y = 1; y <= veil.m_height; ++y)
    for (size_t x = 1; x < across; ++x) {
      auto& sum = veil.m_sums[y * across + x];
      const auto &left = veil.m_sums[y * across + x - 1u], &up = veil.m_sums[(y - 1u) * across + x];
      const auto& corner = veil.m_sums[(y - 1u) * across + x - 1u];
      sum.covered += left.covered + up.covered - corner.covered;
      sum.wide += left.wide + up.wide - corner.wide;
    }
  return veil;
}

} // namespace warvk::host::dxvkcore
