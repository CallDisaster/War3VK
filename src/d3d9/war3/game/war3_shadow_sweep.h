// war3_shadow_sweep.h - whether the shadow of a thing reaches the view
//
// The game lists what its view volume touches. A thing just outside may still
// shade ground inside: the shadow of its sphere is laid on the ground there,
// and that ellipse is tested against the view.
//
// Plain numbers only: the tests build this header alone.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace warvk::sweep {

// No shadow is followed further than this over the ground.
constexpr float MaxReach = 4096.0f;

// Six planes, normals to the outside (Game.dll 0D2060): a sphere is out when it
// stands further than its radius before one of them.
struct Volume {
  const float* planes = nullptr; // 6 * 4
  bool touches(const float at[3], float radius) const {
    for (int i = 0; i < 6; ++i) {
      const float* p = planes + 4 * i;
      if (p[0] * at[0] + p[1] * at[1] + p[2] * at[2] + p[3] > radius)
        return false;
    }
    return true;
  }
  bool touches(const float low[3], const float high[3]) const {
    for (int i = 0; i < 6; ++i)
      if (nearest(i, low, high) > 0.0f)
        return false;
    return true;
  }
  // Of the corners of a box, how far the one deepest inside is before plane i.
  float nearest(int i, const float low[3], const float high[3]) const {
    const float* p = planes + 4 * i;
    float at = p[3];
    for (int a = 0; a < 3; ++a)
      at += p[a] * (p[a] > 0.0f ? low[a] : high[a]);
    return at;
  }
};

// From the sun, of any length; false when no shadow falls to the ground.
struct Sun {
  float x = 0.0f, y = 0.0f, z = 0.0f; // a unit vector, z below zero
  bool set(float dx, float dy, float dz) {
    const float length = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!std::isfinite(length) || !(length > 1.0e-4f) || !(dz < 0.0f)) {
      x = y = z = 0.0f;
      return false;
    }
    x = dx / length;
    y = dy / length;
    z = dz / length;
    return true;
  }
  bool shines() const { return z < 0.0f; }

  // The way of a shadow whose caster's top stands `height` over the ground.
  void way(float height, float step[3]) const {
    float length = std::max(height, 0.0f) / std::max(-z, 1.0e-3f);
    const float flat = std::sqrt(x * x + y * y);
    if (flat * length > MaxReach)
      length = MaxReach / flat;
    step[0] = x * length;
    step[1] = y * length;
    step[2] = z * length;
  }
};

// The heights of the ground in view, by squares of the game's sectors. A shadow
// ends where the ground is: with the lowest valley in view as the ground
// everywhere, far more things would be kept than shade something.
struct Ground {
  static constexpr int Side = 48;
  static constexpr float Square = 512.0f;
  float x = 0.0f, y = 0.0f;       // the corner of the first square
  float lowest = INFINITY;        // of all
  float highest = -INFINITY;
  bool squares = false;           // else these two stand everywhere
  float low[Side][Side], high[Side][Side];

  void everywhere(float from, float to) {
    lowest = from;
    highest = to;
    squares = false;
  }
  // `next(i, x, y, low, high)` hands out the squares (their low corners) until it
  // returns false; it is asked twice. False: they span more than the table.
  template<typename Next> bool set(Next&& next) {
    float x0 = INFINITY, y0 = INFINITY, x1 = -INFINITY, y1 = -INFINITY, sx, sy, from, to;
    everywhere(INFINITY, -INFINITY);
    for (uint32_t i = 0; next(i, sx, sy, from, to); ++i) {
      if (!std::isfinite(sx) || !std::isfinite(sy) || !std::isfinite(from) || !std::isfinite(to))
        return false;
      x0 = std::min(x0, sx);
      y0 = std::min(y0, sy);
      x1 = std::max(x1, sx);
      y1 = std::max(y1, sy);
      lowest = std::min(lowest, from);
      highest = std::max(highest, to);
    }
    if (!std::isfinite(lowest) || x1 - x0 > Square * float(Side - 1) || y1 - y0 > Square * float(Side - 1))
      return false;
    x = x0;
    y = y0;
    for (int r = 0; r < Side; ++r) {
      std::fill(low[r], low[r] + Side, INFINITY);
      std::fill(high[r], high[r] + Side, -INFINITY);
    }
    for (uint32_t i = 0; next(i, sx, sy, from, to); ++i) {
      const int r = int((sy - y0) / Square + 0.5f), c = int((sx - x0) / Square + 0.5f);
      low[r][c] = std::min(low[r][c], from);
      high[r][c] = std::max(high[r][c], to);
    }
    return squares = true;
  }
  // False: nothing of the ground in view lies there.
  bool under(float x0, float y0, float x1, float y1, float& from, float& to) const {
    from = lowest;
    to = highest;
    if (!squares)
      return true;
    const auto index = [](float v) { return int(std::floor(std::clamp(v / Square, -1.0f, float(Side)))); };
    const int c0 = std::max(index(x0 - x), 0), c1 = std::min(index(x1 - x), Side - 1);
    const int r0 = std::max(index(y0 - y), 0), r1 = std::min(index(y1 - y), Side - 1);
    from = INFINITY;
    to = -INFINITY;
    for (int r = r0; r <= r1; ++r)
      for (int c = c0; c <= c1; ++c) {
        from = std::min(from, low[r][c]);
        to = std::max(to, high[r][c]);
      }
    return from <= to;
  }
};

// Shadows also fall on what stands on the ground.
constexpr float Standing = 150.0f;

inline bool ShadowReaches(const Volume& volume, const Sun& sun, const float at[3], float radius, const Ground& ground) {
  if (!sun.shines() || !(radius > 0.0f))
    return false;
  const float top = at[2] + radius;
  if (!(top > ground.lowest))
    return false;
  // The light's way over the ground for each unit it comes down, and its
  // direction there; the shadow of a sphere is longer by the same slant.
  const float flat = std::sqrt(sun.x * sun.x + sun.y * sun.y);
  const float slope = std::min(flat / -sun.z, MaxReach / (top - ground.lowest));
  const float ux = flat > 1.0e-6f ? sun.x / flat : 1.0f, uy = flat > 1.0e-6f ? sun.y / flat : 0.0f;
  const float along = radius * std::sqrt(1.0f + slope * slope);
  const auto center = [&](float height, float& x, float& y) {
    x = at[0] + ux * slope * (at[2] - height);
    y = at[1] + uy * slope * (at[2] - height);
  };
  // Laid on the lowest ground of all it crosses certain squares; no shadow
  // ends below the lowest of these.
  float from = ground.lowest, to = std::max(at[2], from), x0, y0, x1, y1;
  for (int turn = 0; turn < 4; ++turn) {
    float low, high;
    center(from, x0, y0);
    center(to, x1, y1);
    if (!ground.under(std::min(x0, x1) - along, std::min(y0, y1) - along, std::max(x0, x1) + along, std::max(y0, y1) + along, low, high))
      return false;
    if (!(top > low))
      return false; // it stands under the ground it could shade
    // Above its middle a shadow is hardly outside the thing itself.
    high = std::max(std::min(high + Standing, at[2]), low);
    const bool settled = low <= from + 1.0f && high >= to - 1.0f;
    from = std::max(from, low);
    to = std::max(std::min(to, high), from);
    if (settled)
      break;
  }
  // Between the ellipses at two heights each plane is passed evenly, or the
  // straight line keeps more. Toward the sun a shadow does not begin before the
  // thing does: near its own height the ellipse is cut short on that side.
  const auto crosses = [&](float upper, float lower) {
    float ax, ay, bx, by, first = 0.0f, last = 1.0f;
    center(upper, ax, ay);
    center(lower, bx, by);
    const auto sunward = [&](float height) { return std::min(along, slope * std::max(at[2] - height, 0.0f) + radius); };
    const float upperBack = sunward(upper), lowerBack = sunward(lower);
    for (int i = 0; i < 6; ++i) {
      const float* p = volume.planes + 4 * i;
      const float a = p[0] * ux + p[1] * uy, c = radius * (p[1] * ux - p[0] * uy);
      const auto size = [&](float back) {
        const float l = a * (a > 0.0f ? back : along);
        return std::sqrt(l * l + c * c);
      };
      const float before = p[0] * ax + p[1] * ay + p[2] * upper + p[3] - size(upperBack);
      const float after = p[0] * bx + p[1] * by + p[2] * lower + p[3] - size(lowerBack);
      if (!std::isfinite(before) || !std::isfinite(after) || (before > 0.0f && after > 0.0f))
        return false;
      if (before > 0.0f)
        first = std::max(first, before / (before - after));
      else if (after > 0.0f)
        last = std::min(last, before / (before - after));
      if (first > last)
        return false;
    }
    return true;
  };
  const float whole = slope > 1.0e-3f ? at[2] - (along - radius) / slope : at[2]; // below, the ellipse is complete
  if (whole >= to || whole <= from)
    return crosses(to, from);
  return crosses(whole, from) || crosses(to, whole);
}

// The same for an upright box, the space of a decoration. At a height below its
// top its shadow is its own rectangle, drawn out along the light's way from
// there: what it covers grows evenly with the way down.
inline bool ShadowReaches(const Volume& volume, const Sun& sun, const float low[3], const float high[3], const Ground& ground) {
  const float top = high[2];
  if (!sun.shines() || !(top > ground.lowest) || !(low[0] <= high[0] && low[1] <= high[1] && low[2] <= top))
    return false;
  const float flat = std::sqrt(sun.x * sun.x + sun.y * sun.y);
  const float slope = std::min(flat / -sun.z, MaxReach / (top - ground.lowest));
  const float sx = flat > 1.0e-6f ? sun.x / flat * slope : 0.0f, sy = flat > 1.0e-6f ? sun.y / flat * slope : 0.0f;
  float from = ground.lowest, to = top;
  for (int turn = 0; turn < 4; ++turn) {
    const float dx = sx * (top - from), dy = sy * (top - from);
    float lower, upper;
    if (!ground.under(low[0] + std::min(dx, 0.0f), low[1] + std::min(dy, 0.0f), high[0] + std::max(dx, 0.0f),
            high[1] + std::max(dy, 0.0f), lower, upper))
      return false;
    if (!(top > lower))
      return false;
    upper = std::max(std::min(upper + Standing, top), lower);
    const bool settled = lower <= from + 1.0f && upper >= to - 1.0f;
    from = std::max(from, lower);
    to = std::max(std::min(to, upper), from);
    if (settled)
      break;
  }
  float first = 0.0f, last = 1.0f; // of the way from `to` down to `from`
  for (int i = 0; i < 6; ++i) {
    const float* p = volume.planes + 4 * i;
    const float ahead = std::min(p[0] * sx + p[1] * sy, 0.0f);
    const auto before = [&](float height) {
      const float a[3] = {low[0], low[1], height}, b[3] = {high[0], high[1], height};
      return volume.nearest(i, a, b) + ahead * (top - height);
    };
    const float above = before(to), below = before(from);
    if (!std::isfinite(above) || !std::isfinite(below) || (above > 0.0f && below > 0.0f))
      return false;
    if (above > 0.0f)
      first = std::max(first, above / (above - below));
    else if (below > 0.0f)
      last = std::min(last, above / (above - below));
    if (first > last)
      return false;
  }
  return true;
}

// The game looks for units on a rectangle of the ground: lowest y, lowest x,
// highest y, highest x (Game.dll 361D00). Grown to where casters up to `height`
// over the ground may stand whose shadow falls into it.
inline void GrowTowardSun(float rect[4], const Sun& sun, float height, float most) {
  if (!sun.shines())
    return;
  float step[3];
  sun.way(height, step);
  const float dx = std::clamp(step[0], -most, most), dy = std::clamp(step[1], -most, most);
  rect[0] -= std::max(dy, 0.0f);
  rect[1] -= std::max(dx, 0.0f);
  rect[2] += std::max(-dy, 0.0f);
  rect[3] += std::max(-dx, 0.0f);
}

inline void GrowToCircle(float rect[4], const float at[3], float range) {
  rect[0] = std::min(rect[0], at[1] - range);
  rect[1] = std::min(rect[1], at[0] - range);
  rect[2] = std::max(rect[2], at[1] + range);
  rect[3] = std::max(rect[3], at[0] + range);
}

inline bool InRect(const float rect[4], float x, float y, float margin) {
  return y >= rect[0] - margin && x >= rect[1] - margin && y <= rect[2] + margin && x <= rect[3] + margin;
}

// What becomes of a sprite the gathering comes to. The game walks trees: a unit
// or an effect on the ground is a root, what a spell or a script attached to it
// hangs below. An attached one keeps its place on its owner, near (0, 0, 0),
// not on the map, and is drawn along with it: no question of where it stands
// makes sense. Its own visit is what picks its animation and lets it fade in,
// so it must never be missing while its root is there.
enum class Visit {
  AsGame,   // the game's own way
  Keep,     // listed though it may be outside of the view
  PassOver, // left alone; the game would not have come here
};
struct Visited {
  bool root = false;
  bool rootPassed = false; // of an attached one: its root was passed over
  bool inView = false;     // the rest is asked of roots only
  bool shades = false;     // its shadow, or it itself at its true size, reaches the view
  bool inGameRect = false; // on the rectangle the game itself would look at
  bool moves = false;      // its visit runs parts of its own that may move it
};
inline Visit WayOf(const Visited& v) {
  if (!v.root)
    return v.rootPassed ? Visit::PassOver : Visit::AsGame;
  if (v.inView)
    return Visit::AsGame;
  if (v.shades)
    return Visit::Keep;
  // One that moves only while it is visited would never arrive if passed over.
  return v.inGameRect || v.moves ? Visit::AsGame : Visit::PassOver;
}

} // namespace warvk::sweep
