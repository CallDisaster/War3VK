// Where a picture is seen through: the tile sums against counting every texel.
#include "texture_veil.h"

#include <cstdio>

using namespace warvk::host::dxvkcore;

#define CHECK(x) \
  do { \
    if (!(x)) { \
      std::printf("texture_veil_test.cpp:%d: %s\n", __LINE__, #x); \
      return 1; \
    } \
  } while (0)

namespace {
template <typename Alpha>
std::vector<uint8_t> Argb(uint32_t width, uint32_t height, Alpha alpha) {
  std::vector<uint8_t> texels(size_t(width) * height * 4u);
  for (uint32_t y = 0; y < height; ++y)
    for (uint32_t x = 0; x < width; ++x)
      texels[(size_t(y) * width + x) * 4u + 3u] = uint8_t(alpha(int(x), int(y)));
  return texels;
}
bool Whole(const TextureVeil& veil) { return veil.seenThrough(0.0f, 0.0f, 1.0f, 1.0f); }
} // namespace

int main() {
  // A leaf: solid, with a rim of one texel.
  const auto leaf = Argb(64, 64, [](int x, int y) {
    const int d = (x - 32) * (x - 32) + (y - 32) * (y - 32);
    return d < 400 ? 255 : d < 440 ? 128 : 0;
  });
  CHECK(!Whole(MeasureVeil(D3DFMT_A8R8G8B8, leaf.data(), 64, 64)));

  const auto glass = Argb(64, 64, [](int x, int) { return x < 32 ? 255 : 120; });
  const auto veil = MeasureVeil(D3DFMT_A8R8G8B8, glass.data(), 64, 64);
  CHECK(veil.any() && Whole(veil));
  CHECK(!veil.seenThrough(0.0f, 0.0f, 0.5f, 1.0f) && veil.seenThrough(0.5f, 0.0f, 1.0f, 1.0f));
  CHECK(!veil.seenThrough(3.05f, -0.9f, 3.45f, -0.2f) && veil.seenThrough(-0.45f, 7.1f, -0.1f, 7.9f)); // it repeats
  CHECK(veil.seenThrough(0.9f, 0.9f, 1.1f, 1.1f) && !veil.seenThrough(0.96875f, 0.0f, 1.4f, 1.0f));
  CHECK(veil.seenThrough(0.0f, 0.0f, 5.0f, 0.1f) && veil.seenThrough(NAN, 0.0f, NAN, 1.0f));
  CHECK(veil.seenThrough(0.75f, 0.5f, 0.75f, 0.5f) && !veil.seenThrough(0.25f, 0.5f, 0.25f, 0.5f));

  // Nothing middling, no alpha in the format, nothing drawn at all.
  const auto solid = Argb(64, 64, [](int, int) { return 255; }), none = Argb(64, 64, [](int, int) { return 0; });
  CHECK(!MeasureVeil(D3DFMT_A8R8G8B8, solid.data(), 64, 64).any());
  CHECK(!MeasureVeil(D3DFMT_X8R8G8B8, glass.data(), 64, 64).any());
  CHECK(!MeasureVeil(D3DFMT_A8R8G8B8, none.data(), 64, 64).any());
  TextureVeil every;
  CHECK(!every.any() && !Whole(every));
  every.setEverywhere();
  CHECK(every.any() && Whole(every));

  // Random blobs, sizes and parts.
  uint32_t seed = 7;
  const auto random = [&seed] { return (seed = seed * 1664525u + 1013904223u) >> 8; };
  int asked = 0, through = 0;
  for (int turn = 0; turn < 200; ++turn) {
    const uint32_t w = 4u << random() % 6u, h = 4u << random() % 6u;
    std::vector<uint8_t> a(size_t(w) * h);
    for (uint32_t by = 0; by < h; by += 4)
      for (uint32_t bx = 0; bx < w; bx += 4) {
        const uint8_t value = random() % 3u ? 255u : random() % 2u ? 0u : 130u;
        for (uint32_t i = 0; i < 16u; ++i)
          a[size_t(by + i / 4u) * w + bx + i % 4u] = value;
      }
    const auto m = MeasureVeil(D3DFMT_A8, a.data(), w, h);
    if (!m.any())
      continue;
    const auto middling = [&](uint32_t x, uint32_t y) {
      const uint8_t value = a[size_t(y) * w + x];
      return value >= 8u && value < 230u;
    };
    for (int q = 0; q < 50; ++q) {
      const uint32_t across = w / 4u, down = h / 4u, x0 = random() % across, y0 = random() % down;
      const uint32_t nx = 1u + random() % across, ny = 1u + random() % down;
      uint64_t covered = 0, wide = 0;
      for (uint32_t y = y0 * 4u; y < (y0 + ny) * 4u; ++y)
        for (uint32_t x = x0 * 4u; x < (x0 + nx) * 4u; ++x) {
          const uint32_t px = x % w, py = y % h;
          covered += a[size_t(py) * w + px] >= 8u;
          wide += middling(px, py) && middling(px ? px - 1u : 0u, py) && middling(std::min(px + 1u, w - 1u), py) &&
              middling(px, py ? py - 1u : 0u) && middling(px, std::min(py + 1u, h - 1u));
        }
      const float shift = float(int(random() % 5u) - 2);
      const bool got = m.seenThrough(float(x0) / float(across) + shift, float(y0) / float(down) - shift,
          float(x0 + nx) / float(across) + shift, float(y0 + ny) / float(down) - shift);
      CHECK(got == (wide * 3u > covered));
      ++asked;
      through += got;
    }
  }
  CHECK(through > 100 && asked - through > 100);

  // DXT3 states its alpha, 0 to 15.
  std::vector<uint8_t> blocks(16u * 16u * 16u);
  for (const uint8_t alpha : {uint8_t(0x77), uint8_t(0xff)}) {
    for (size_t b = 0; b < blocks.size(); b += 16u)
      std::fill_n(&blocks[b], 8u, alpha);
    CHECK(Whole(MeasureVeil(D3DFMT_DXT3, blocks.data(), 64, 64)) == (alpha == 0x77));
  }
  // DXT5 mixes two: six steps between them, or four and then 0 and 255.
  const auto dxt5 = [](uint8_t a, uint8_t b, uint32_t index) {
    uint8_t block[16] = {a, b};
    uint64_t bits = 0;
    for (int i = 0; i < 16; ++i)
      bits |= uint64_t(index) << (3 * i);
    for (int i = 0; i < 6; ++i)
      block[2 + i] = uint8_t(bits >> (8 * i));
    return MeasureVeil(D3DFMT_DXT5, block, 4, 4).any();
  };
  CHECK(!dxt5(255, 0, 0) && dxt5(255, 0, 4) && !dxt5(0, 255, 7) && !dxt5(0, 255, 6) && dxt5(100, 120, 3));
  std::printf("texture veil: %d of %d parts seen through\n", through, asked);
  return 0;
}
