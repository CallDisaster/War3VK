// Where the water's picture of the mirrored models applies (war3_water_mirror.h).
#include "../war3_water_mirror.h"
#include <cstdio>

using dxvk::war3::render::WaterMirrorPlane;

static int g_failed = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("FAILED line %d: %s\n", __LINE__, #condition); ++g_failed; } } while (0)

struct Vertex { float x, y, z, rest[6]; };

// A tile whose south-west corner is (x, y).
static void tile(WaterMirrorPlane& plane, float x, float y, float z, float slope = 0.0f) {
  const Vertex v[4] = {{x, y, z, {}}, {x + 128, y, z, {}}, {x, y + 128, z + slope, {}}, {x + 128, y + 128, z + slope, {}}};
  plane.add(reinterpret_cast<const uint8_t*>(v), sizeof(Vertex));
}

static void lake(WaterMirrorPlane& plane, float x, float y, int side, float z) {
  for (int i = 0; i < side * side; ++i)
    tile(plane, x + 128.0f * float(i % side), y + 128.0f * float(i / side), z);
}

using P = std::array<float, 3>;

int main() {
  WaterMirrorPlane plane;
  const P eye{0, -1000, 1500};

  // Nothing seen yet; then a frame late.
  plane.begin();
  CHECK(!plane.valid());
  lake(plane, -512, 0, 8, -90);
  CHECK(!plane.valid());
  plane.begin();
  CHECK(plane.valid() && plane.height() == -90.0f);
  lake(plane, -512, 0, 8, -90);

  // A ship on the lake; the same ship far inland; a wreck under the water.
  CHECK(plane.shows({-50, 400, -100}, {50, 500, 100}, eye));
  CHECK(!plane.shows({-50, 4000, -100}, {50, 4100, 100}, eye));
  CHECK(!plane.shows({-50, 400, -300}, {50, 500, -91}, eye));
  // A flyer behind the far shore shows where the line to its mirror image
  // meets the water, nearer to the eye.
  CHECK(!plane.shows({-50, 1300, -90}, {50, 1400, -60}, eye));
  CHECK(plane.shows({-50, 1300, 300}, {50, 1400, 500}, eye));
  // From under the water nothing is reflected; a bad box is not either.
  CHECK(!plane.shows({-50, 400, -100}, {50, 500, 100}, {0, 0, -200}));
  CHECK(!plane.shows({NAN, 400, -100}, {50, 500, 100}, eye));
  // Off the map: clamped, never out of the table.
  CHECK(!plane.shows({-1e7f, -1e7f, 0}, {-1e7f + 9, -1e7f + 9, 100}, eye));
  CHECK(plane.shows({-1e7f, -1e7f, 0}, {1e7f, 1e7f, 100}, eye));

  // The next frame's water replaces it, table and all.
  plane.begin();
  lake(plane, 4096, 4096, 8, -90);
  plane.begin();
  CHECK(!plane.shows({-50, 400, -100}, {50, 500, 100}, eye));
  CHECK(plane.shows({4400, 4400, -100}, {4500, 4500, 100}, eye));

  // Two levels: the larger wins, and the current one keeps its place until
  // the other has half as many tiles again.
  lake(plane, 0, 0, 8, -90);        // 64
  lake(plane, 4096, 0, 9, 38);      // 81
  plane.begin();
  CHECK(plane.height() == -90.0f);
  // Then it fades out before the other fades in, over the time that passes;
  // a long stall is no jump.
  const auto both = [&](int low, int high) {
    lake(plane, 0, 0, low, -90);
    lake(plane, 4096, 0, high, 38);
  };
  const auto near = [](float a, float b) { return std::abs(a - b) < 1e-4f; };
  both(8, 10);                      // 64, 100
  plane.begin(0.05f);
  CHECK(plane.height() == -90.0f && near(plane.strength(), 0.75f));
  both(8, 10);
  plane.begin(5.0f);
  CHECK(plane.height() == -90.0f && near(plane.strength(), 0.25f));
  // Turned back while the first is the larger again: it comes back.
  both(10, 8);
  plane.begin(0.05f);
  CHECK(plane.height() == -90.0f && near(plane.strength(), 0.5f));
  both(8, 10);
  plane.begin(0.05f);
  // Leaving, the other only has to stay the larger.
  both(8, 9);                       // 64, 81
  plane.begin(0.1f);
  CHECK(plane.height() == 38.0f && plane.strength() == 0.0f);
  both(8, 10);
  plane.begin(0.05f);
  CHECK(plane.height() == 38.0f && near(plane.strength(), 0.25f));
  for (int i = 0; i < 9; ++i) {
    both(8, 10);
    plane.begin(0.02f);
  }
  CHECK(plane.height() == 38.0f && plane.strength() == 1.0f);
  both(8, 10);
  plane.begin(0.02f);
  // Only water at that height counts as the mirror.
  CHECK(!plane.shows({300, 300, 0}, {400, 400, 200}, eye));
  CHECK(plane.shows({4400, 300, 0}, {4500, 400, 200}, eye));
  lake(plane, 0, 0, 8, -90);
  lake(plane, 4096, 0, 7, 38);      // 49
  plane.begin(0.02f);
  CHECK(plane.height() == 38.0f && plane.strength() == 1.0f);
  // Gone from the view: the other at once, and whole. So is a cut of the
  // camera in the middle of a fade.
  lake(plane, 0, 0, 2, -90);
  plane.begin(0.02f);
  CHECK(plane.height() == -90.0f && plane.strength() == 1.0f);
  both(2, 8);
  plane.begin(0.1f);
  CHECK(near(plane.strength(), 0.5f));
  lake(plane, 4096, 0, 8, 38);
  plane.begin(0.02f);
  CHECK(plane.height() == 38.0f && plane.strength() == 1.0f);

  // A sloping tile between two levels has no height; a tile off the largest
  // map or with a bad corner is left out.
  for (int i = 0; i < 100; ++i)
    tile(plane, 128.0f * float(i), 0, 0, 128);
  tile(plane, 1e6f, 0, 7);
  tile(plane, NAN, 0, 7);
  tile(plane, 0, 512, 5);
  plane.begin();
  CHECK(plane.valid() && (plane.height() == 5.0f || plane.height() == 7.0f));

  // No water in view, and switched off.
  plane.begin();
  CHECK(!plane.valid());
  lake(plane, 0, 0, 4, 0);
  plane.clear();
  CHECK(!plane.valid() && !plane.shows({0, 0, 0}, {100, 100, 100}, eye));

  std::printf(g_failed ? "war3_water_mirror: %d FAILED\n" : "war3_water_mirror: PASS\n", g_failed);
  return g_failed != 0;
}
