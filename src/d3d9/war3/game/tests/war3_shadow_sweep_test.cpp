// Shadows from outside the view (war3_shadow_sweep.h).
#include "../war3_shadow_sweep.h"

#include <cstdio>
#include <initializer_list>
#include <random>

using namespace warvk::sweep;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
  if (!ok) {
    ++failures;
    std::printf("FAIL %s\n", what);
  }
}

// A view straight down: 1000 x 800 around the origin, up to 2000 high.
const float boxPlanes[24] = {1, 0, 0, -500, -1, 0, 0, -500, 0, 1, 0, -400, 0, -1, 0, -400, 0, 0, 1, -2000, 0, 0, -1, -500};

bool reaches(const Sun& sun, float x, float y, float z, float r, float floor = 0.0f) {
  const float at[3] = {x, y, z};
  static Ground ground;
  ground.everywhere(floor, floor);
  return ShadowReaches(Volume{boxPlanes}, sun, at, r, ground);
}
} // namespace

int main() {
  // What hangs on a unit is never judged by its place, whatever that seems to
  // be: it goes the way of its root. (1.31.04 passed it over unless the middle
  // of the map was in view, and spell effects stopped half way.)
  for (int bits = 0; bits < 32; ++bits) {
    const bool rootPassed = bits & 1, inView = bits & 2, shades = bits & 4, inRect = bits & 8, moves = bits & 16;
    check(WayOf({false, rootPassed, inView, shades, inRect, moves}) == (rootPassed ? Visit::PassOver : Visit::AsGame), "attached");
    check(WayOf({true, rootPassed, inView, shades, inRect, moves}) ==
        (inView ? Visit::AsGame : shades ? Visit::Keep : inRect || moves ? Visit::AsGame : Visit::PassOver), "root");
  }

  Sun sun;
  check(!sun.set(0.0f, 0.0f, 0.0f) && !sun.shines(), "no direction");
  check(!sun.set(1.0f, 0.0f, 0.2f) && !sun.shines(), "light from below");
  check(!sun.set(NAN, 0.0f, -1.0f) && !sun.shines(), "not a number");

  // From the west, 45 degrees: shadows fall to the east as long as the thing is high.
  check(sun.set(2.0f, 0.0f, -2.0f), "west sun");
  check(std::abs(sun.x - 0.70710678f) < 1.0e-5f, "unit length");
  check(reaches(sun, -640.0f, 0.0f, 60.0f, 60.0f), "a unit west of the view shades into it");
  check(!reaches(sun, 650.0f, 0.0f, 60.0f, 60.0f), "one in the east does not");
  check(!reaches(sun, -800.0f, 0.0f, 60.0f, 60.0f), "too far away");
  check(reaches(sun, -800.0f, 0.0f, 300.0f, 60.0f), "but a flyer there does");
  check(!reaches(sun, -650.0f, 600.0f, 60.0f, 60.0f), "it passes north of the view");
  check(reaches(sun, -800.0f, 0.0f, 60.0f, 60.0f, -200.0f), "onto lower ground");
  check(reaches(sun, 0.0f, 0.0f, 60.0f, 60.0f), "inside");
  check(!reaches(sun, -650.0f, 0.0f, 60.0f, 0.0f), "without a size");

  // A flat sun does not reach to the end of the world.
  check(sun.set(1.0f, 0.0f, -0.0001f), "flat sun");
  check(reaches(sun, -500.0f - MaxReach + 100.0f, 0.0f, 60.0f, 60.0f), "within the reach");
  check(!reaches(sun, -500.0f - MaxReach - 200.0f, 0.0f, 60.0f, 60.0f), "beyond it");

  // The rectangle grows only toward the sun: y and x, lowest then highest.
  float rect[4] = {-400.0f, -500.0f, 400.0f, 500.0f};
  sun.set(1.0f, -1.0f, -1.41421356f);
  GrowTowardSun(rect, sun, 600.0f, 2560.0f);
  check(std::abs(rect[1] + 500.0f + 424.264f) < 0.1f && rect[3] == 500.0f, "x");
  check(rect[0] == -400.0f && std::abs(rect[2] - 400.0f - 424.264f) < 0.1f, "y");
  check(InRect(rect, -900.0f, 800.0f, 0.0f) && !InRect(rect, 600.0f, 0.0f, 0.0f) && InRect(rect, 600.0f, 0.0f, 100.0f), "inside it");
  sun.set(1.0f, 0.0f, -0.01f);
  float most[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  GrowTowardSun(most, sun, 600.0f, 2560.0f);
  check(most[1] == -2560.0f && most[3] == 0.0f, "no further than asked");
  const float light[3] = {700.0f, 0.0f, 100.0f};
  float grown[4] = {-400.0f, -500.0f, 400.0f, 500.0f};
  GrowToCircle(grown, light, 300.0f);
  check(grown[3] == 1000.0f && grown[1] == -500.0f && grown[0] == -400.0f && grown[2] == 400.0f, "a light");

  // On flat ground, against single points of the sphere: whatever one of them
  // shades in the view, on the ground or on what stands there, the thing is
  // kept for it; and what is kept shades something at least near the view.
  std::mt19937 random(20261229u);
  std::uniform_real_distribution<float> place(-2500.0f, 2500.0f), size(20.0f, 200.0f), turn(-1.0f, 1.0f), unit(0.0f, 1.0f);
  static Ground flat;
  flat.everywhere(0.0f, 0.0f);
  int seen = 0, missed = 0, extra = 0, outside = 0;
  for (int n = 0; n < 60000; ++n) {
    if (!sun.set(turn(random), turn(random), -0.15f - 0.85f * std::abs(turn(random))))
      continue;
    const float r = size(random), at[3] = {place(random), place(random), 0.5f * r + size(random)};
    const Volume volume{boxPlanes};
    bool any = false, near = false;
    for (int k = 0; k < 200; ++k) {
      // A point on the sphere's outline as the sun sees it, or within it.
      float q[3] = {turn(random), turn(random), turn(random)};
      const float length = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
      const float part = r * (k & 1 ? 1.0f : unit(random)) / std::max(length, 1.0e-3f);
      const float height = k & 2 ? 0.0f : std::min(Standing, at[2]) * unit(random);
      const float s = (at[2] + q[2] * part - height) / -sun.z;
      if (s < 0.0f)
        continue;
      const float p[3] = {at[0] + q[0] * part + sun.x * s, at[1] + q[1] * part + sun.y * s, height};
      any = any || volume.touches(p, 0.0f);
      near = near || volume.touches(p, 60.0f + 0.3f * r);
    }
    const bool answer = ShadowReaches(volume, sun, at, r, flat);
    seen += answer;
    missed += any && !answer;
    extra += answer && !near;
    float ground[4] = {-400.0f, -500.0f, 400.0f, 500.0f};
    GrowTowardSun(ground, sun, at[2] + r, MaxReach);
    outside += answer && !InRect(ground, at[0], at[1], r);
  }
  check(seen > 1000, "some reach the view");
  check(!missed, "none is missed");
  check(extra < seen / 20, "few are taken without a reason");
  check(!outside, "each stands on the grown rectangle");

  // Hills and a valley: 6 x 5 squares, some of them not in view. Whatever point
  // of a square's ground lies in the view and in the light's way from a point
  // of the sphere, the thing is kept for it.
  static Ground hills;
  float heights[5][6];
  std::uniform_real_distribution<float> height(-600.0f, 500.0f);
  int kept = 0, plain = 0, lost = 0, hits = 0;
  for (int map = 0; map < 200; ++map) {
    for (auto& row : heights)
      for (float& h : row)
        h = unit(random) < 0.2f ? INFINITY : height(random);
    heights[0][0] = heights[4][5] = -100.0f;
    check(hills.set([&](uint32_t i, float& x, float& y, float& low, float& high) {
      uint32_t k = 0;
      for (int row = 0; row < 5; ++row)
        for (int c = 0; c < 6; ++c)
          if (std::isfinite(heights[row][c]) && k++ == i) {
            x = -1536.0f + 512.0f * float(c);
            y = -1280.0f + 512.0f * float(row);
            low = heights[row][c];
            high = low + 100.0f;
            return true;
          }
      return false;
    }), "a table of squares");
    static Ground lowest;
    lowest.everywhere(hills.lowest, INFINITY);
    for (int n = 0; n < 500; ++n) {
      if (!sun.set(turn(random), turn(random), -0.15f - 0.85f * std::abs(turn(random))))
        continue;
      const float r = size(random), at[3] = {place(random), place(random), height(random) + r};
      const Volume volume{boxPlanes};
      const bool answer = ShadowReaches(volume, sun, at, r, hills);
      kept += answer;
      plain += ShadowReaches(volume, sun, at, r, lowest);
      for (int k = 0; k < 40; ++k) {
        float q[3] = {turn(random), turn(random), turn(random)};
        const float length = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        const float s = unit(random) * 2500.0f, part = r * unit(random) / std::max(length, 1.0f);
        const float p[3] = {at[0] + q[0] * part + sun.x * s, at[1] + q[1] * part + sun.y * s, at[2] + q[2] * part + sun.z * s};
        const int c = int(std::floor((p[0] + 1536.0f) / 512.0f)), row = int(std::floor((p[1] + 1280.0f) / 512.0f));
        if (c < 0 || c > 5 || row < 0 || row > 4 || !(p[2] >= heights[row][c] && p[2] <= std::min(heights[row][c] + 100.0f + Standing, at[2])) || !volume.touches(p, 0.0f))
          continue;
        ++hits;
        lost += !answer;
      }
    }
  }
  check(hits > 1000 && kept > 1000 && kept < plain, "hills: some are kept, fewer than for the lowest valley");
  check(!lost, "hills: none is missed");
  // Boxes: every point of the box, followed along the light down to a height
  // where something may be shaded, is found.
  int boxHits = 0, boxKept = 0, boxLost = 0, boxLoose = 0;
  for (int i = 0; i < 20000; ++i) {
    if (!sun.set(turn(random), turn(random), -0.15f - unit(random)))
      continue;
    float low[3] = {place(random), place(random), height(random)}, high[3];
    for (int a = 0; a < 3; ++a)
      high[a] = low[a] + size(random) * (a == 2 ? 6.0f : 3.0f);
    const Volume volume{boxPlanes};
    const bool answer = ShadowReaches(volume, sun, low, high, hills);
    boxKept += answer;
    bool any = false;
    for (int k = 0; k < (answer ? 600 : 60); ++k) {
      // Down to a height just over the ground of some square.
      const float ground = heights[int(unit(random) * 4.99f)][int(unit(random) * 5.99f)];
      if (!std::isfinite(ground))
        continue;
      const float q[3] = {low[0] + unit(random) * (high[0] - low[0]), low[1] + unit(random) * (high[1] - low[1]), low[2] + (k & 1 ? 1.0f : unit(random)) * (high[2] - low[2])};
      const float s = (q[2] - ground - unit(random) * (100.0f + Standing)) / -sun.z;
      if (s < 0.0f)
        continue;
      const float p[3] = {q[0] + sun.x * s, q[1] + sun.y * s, q[2] + sun.z * s};
      const int c = int(std::floor((p[0] + 1536.0f) / 512.0f)), row = int(std::floor((p[1] + 1280.0f) / 512.0f));
      if (c < 0 || c > 5 || row < 0 || row > 4 || !(p[2] >= heights[row][c] && p[2] <= heights[row][c] + 100.0f + Standing) || !volume.touches(p, 0.0f))
        continue;
      any = true;
      ++boxHits;
      boxLost += !answer;
    }
    boxLoose += answer && !any;
  }
  check(boxHits > 1000 && boxKept > 1000, "boxes: some are kept");
  check(!boxLost, "boxes: none is missed");
  { // On flat ground few are kept without a reason: those that pass a corner of
    // the view at a slant, as only its own planes are asked.
    int kept = 0, loose = 0;
    static Ground flat;
    flat.everywhere(0.0f, 0.0f);
    for (int i = 0; i < 20000; ++i) {
      if (!sun.set(turn(random), turn(random), -0.15f - unit(random)))
        continue;
      const float low[3] = {place(random), place(random), 0.0f};
      const float high[3] = {low[0] + 3.0f * size(random), low[1] + 3.0f * size(random), 6.0f * size(random)};
      const Volume volume{boxPlanes};
      if (!ShadowReaches(volume, sun, low, high, flat))
        continue;
      ++kept;
      bool near = false;
      for (int k = 0; k < 400 && !near; ++k) {
        const float q[3] = {low[0] + unit(random) * (high[0] - low[0]), low[1] + unit(random) * (high[1] - low[1]), (k & 1 ? 1.0f : unit(random)) * high[2]};
        const float s = std::max(q[2] - (k & 2 ? 0.0f : unit(random) * Standing), 0.0f) / -sun.z;
        const float p[3] = {q[0] + sun.x * s, q[1] + sun.y * s, q[2] + sun.z * s};
        near = volume.touches(p, 60.0f);
      }
      loose += !near;
    }
    check(kept > 1000 && loose < kept / 5, "boxes: on flat ground most are kept for a reason");
    std::printf("boxes on flat ground: %d kept, %d without a reason\n", kept, loose);
  }
  {
    const float low[3] = {-900.0f, -50.0f, 0.0f}, high[3] = {-800.0f, 50.0f, 500.0f};
    Ground flat;
    flat.everywhere(0.0f, 0.0f);
    const Volume volume{boxPlanes};
    check(sun.set(1.0f, 0.0f, -1.0f) && ShadowReaches(volume, sun, low, high, flat), "500 high, 300 away, 45 degrees");
    const float lower[3] = {-800.0f, 50.0f, 280.0f};
    check(!ShadowReaches(volume, sun, low, lower, flat), "280 high falls short");
    check(sun.set(-1.0f, 0.0f, -1.0f) && !ShadowReaches(volume, sun, low, high, flat), "the sun behind the view");
    check(!volume.touches(low, high), "the box is outside");
    const float across[3] = {-499.0f, 50.0f, 500.0f};
    check(volume.touches(low, across), "a box across the edge");
  }
  std::printf("boxes: %d of 20000 kept, %d of them without a sample, %d points\n", boxKept, boxLoose, boxHits);
  check(!hills.set([](uint32_t i, float& x, float& y, float& low, float& high) {
    x = 40000.0f * float(i);
    y = low = high = 0.0f;
    return i < 2u;
  }) && hills.lowest == 0.0f, "too wide for the table");
  check(!hills.set([](uint32_t, float&, float&, float&, float&) { return false; }), "no ground");
  std::printf("shadow sweep: %s (%d of 60000 reach, %d without a sample; hills %d of %d, %d points)\n", failures ? "FAIL" : "PASS", seen, extra, kept, plain, hits);
  return failures ? 1 : 0;
}
