// war3_occlusion_view.h - what the last pictures of the world hide
//
// The game sends every model and ground piece inside its view, also the ones
// behind a wall: at a level camera that is most of them. The x64 host reduces
// the depth of a finished frame to a small grid (the farthest surface in each
// cell) and the game asks the grid before it queues an object
// (war3/game/war3_occlusion_cull.h).
//
// An object is left out only when nothing of it can reach the picture: its
// box, everything the sun can shade through it, and its reflection in the
// water. For the last there is a second grid: the farthest thing the mirrored
// picture (tools/render_host/dxvk_core/water_mirror.h) shows where the water
// can be seen. Without a grid, with an old one or after a jump of the camera there
// is no answer, and the game draws as it always did.
//
// Plain numbers only: the tests build this header alone.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace warvk::occlusion {

constexpr uint32_t GridWidth = 256u;
constexpr uint32_t GridMaxHeight = 192u;
constexpr uint32_t GridCells = GridWidth * GridMaxHeight;
constexpr float Open = 1.0e30f; // a cell through which the sky is seen

// Matrices are the game's: row vectors, m[row * 4 + column].
struct Picture {
  uint32_t frame = 0;          // the game's frame it was drawn in
  uint32_t width = 0, height = 0;
  uint32_t mirror = 0;         // still water shows a reflection: 1, and 2 with its grid
  float mirrorHeight = 0.0f;
  // From the sun; no shadow is longer than along it. All zero without shadows.
  float light[3] = {0.0f, 0.0f, -1.0f};
  float viewProj[16] = {};
};
static_assert(sizeof(Picture) == 96u);

struct Box {
  float low[3];
  float high[3];
  bool valid() const {
    for (int a = 0; a < 3; ++a)
      if (!std::isfinite(low[a]) || !std::isfinite(high[a]) || low[a] > high[a])
        return false;
    return true;
  }
  void grow(float by) {
    for (int a = 0; a < 3; ++a) {
      low[a] -= by;
      high[a] += by;
    }
  }
};

// The level plane as the picture sees it: at x, y (clip / w) its distance w is
// 1 / (out[0] x + out[1] y + out[2]); not above zero where no ray meets it.
inline bool PlaneInverseW(const float viewProj[16], float height, float out[3]) {
  const float* v = viewProj;
  const double a[3][3] = {{v[0], v[1], v[3]}, {v[4], v[5], v[7]},
      {double(v[8]) * height + v[12], double(v[9]) * height + v[13], double(v[11]) * height + v[15]}};
  // (x, y, 1) of the ground times a is w (x', y', 1): the last column of the
  // inverse gives 1 / w.
  const double c0 = a[0][1] * a[1][2] - a[0][2] * a[1][1], c1 = a[0][2] * a[1][0] - a[0][0] * a[1][2];
  const double c2 = a[0][0] * a[1][1] - a[0][1] * a[1][0];
  const double det = a[2][0] * c0 + a[2][1] * c1 + a[2][2] * c2;
  if (!std::isfinite(det) || !(std::abs(det) > 1.0e-9))
    return false;
  out[0] = float(c0 / det);
  out[1] = float(c1 / det);
  out[2] = float(c2 / det);
  return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}

// The cells of a picture that a thing can touch, the last ones included, and
// how near it comes.
struct Cells {
  uint32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  float nearest = 0.0f;
};

// False when nothing of the box is in the picture.
inline bool CellsOf(const Picture& picture, const Box& box, Cells& out) {
  constexpr float Near = 8.0f;
  const float* m = picture.viewProj;
  const float width = float(picture.width), height = float(picture.height);
  if (!box.valid()) {
    out = {0u, 0u, picture.width - 1u, picture.height - 1u, 0.0f};
    return true;
  }
  float corner[8][3];
  float x0 = INFINITY, x1 = -INFINITY, y0 = INFINITY, y1 = -INFINITY, nearest = INFINITY;
  const auto add = [&](float xw, float yw, float w) {
    const float x = (xw / w * 0.5f + 0.5f) * width, y = (0.5f - yw / w * 0.5f) * height;
    x0 = std::min(x0, x);
    x1 = std::max(x1, x);
    y0 = std::min(y0, y);
    y1 = std::max(y1, y);
    nearest = std::min(nearest, w);
  };
  for (int i = 0; i < 8; ++i) {
    const float p[3] = {(i & 1) ? box.high[0] : box.low[0], (i & 2) ? box.high[1] : box.low[1],
        (i & 4) ? box.high[2] : box.low[2]};
    static constexpr int column[3] = {0, 1, 3};
    for (int c = 0; c < 3; ++c)
      corner[i][c] = p[0] * m[column[c]] + p[1] * m[4 + column[c]] + p[2] * m[8 + column[c]] + m[12 + column[c]];
    if (corner[i][2] >= Near)
      add(corner[i][0], corner[i][1], corner[i][2]);
  }
  // What reaches behind the eye is cut off just before it.
  for (int i = 0; i < 8; ++i)
    for (int bit = 1; bit < 8; bit <<= 1) {
      const float *a = corner[i], *b = corner[i | bit];
      if ((i & bit) || (a[2] >= Near) == (b[2] >= Near))
        continue;
      const float s = (Near - a[2]) / (b[2] - a[2]);
      add(a[0] + (b[0] - a[0]) * s, a[1] + (b[1] - a[1]) * s, Near);
    }
  if (!(x1 >= -1.0f) || !(y1 >= -1.0f) || !(x0 <= width + 1.0f) || !(y0 <= height + 1.0f))
    return false;
  out.x0 = uint32_t(std::clamp(x0 - 1.0f, 0.0f, width - 1.0f));
  out.x1 = uint32_t(std::clamp(x1 + 1.0f, 0.0f, width - 1.0f));
  out.y0 = uint32_t(std::clamp(y0 - 1.0f, 0.0f, height - 1.0f));
  out.y1 = uint32_t(std::clamp(y1 + 1.0f, 0.0f, height - 1.0f));
  out.nearest = nearest * 0.998f - 2.0f;
  return true;
}

// A thing that is seen through writes its depth all the same. What is behind
// it shows, so its cells hide nothing - but where the whole cell is nearer
// than the thing, that is what stands before it, and it still hides. In the
// water's grid 0 is no water.
inline void OpenCells(const Picture& picture, const Cells& at, float* cells, bool water) {
  for (uint32_t y = at.y0; y <= at.y1; ++y)
    for (uint32_t x = at.x0; x <= at.x1; ++x) {
      float& cell = cells[size_t(y) * picture.width + x];
      if (!(cell < at.nearest) && (!water || cell != 0.0f))
        cell = Open;
    }
}

class View {
public:
  View() : m_source(size_t(GridCells) * 2u), m_scratch(GridCells / 4u) { }

  // Where the caller puts a new picture and the water's; ready with accept().
  float* cells() { return m_source.data(); }
  float* waterCells() { return m_source.data() + GridCells; }
  bool accept(const Picture& picture) {
    m_ready = false;
    m_hasPicture = false;
    if (picture.width < 16u || picture.width > GridWidth || picture.height < 9u ||
        picture.height > GridMaxHeight || !perspective(picture.viewProj))
      return false;
    m_picture = picture;
    m_hasPicture = true;
    return true;
  }
  void clear() { m_ready = m_hasPicture = false; }
  bool hasPicture() const { return m_hasPicture; }
  const Picture& picture() const { return m_picture; }

  // Prepares the answers for the view about to be drawn. `floor` is the
  // lowest ground a shadow can fall on.
  bool prepare(const float viewProj[16], float floor) {
    m_ready = false;
    if (!m_hasPicture || !perspective(viewProj) || !std::isfinite(floor))
      return false;
    std::memcpy(m_view, viewProj, sizeof(m_view));
    m_floor = floor;
    if (!eyeOf(viewProj, m_eye) || !relate())
      return false;
    m_moved = moved();
    for (Grid* grid : {&m_scene, &m_water}) {
      const bool water = grid == &m_water;
      if (water && m_picture.mirror != 2u)
        break;
      if (!m_moved) {
        grid->width = m_picture.width;
        grid->height = m_picture.height;
        std::copy_n(water ? waterCells() : cells(), size_t(grid->width) * grid->height, grid->cells.data());
      } else {
        reproject(*grid, water);
      }
      buildLevels(*grid);
    }
    m_slack = m_moved ? 0.0f : 0.1f;
    m_ready = true;
    return true;
  }
  bool ready() const { return m_ready; }
  bool cameraMoved() const { return m_moved; }

  enum class Seen { Nothing, Unknown, Box, Shadow, Reflection };

  // Nothing of the box, of the shadow it can cast or of its reflection shows.
  bool hides(const Box& box) const { return look(box) == Seen::Nothing; }
  Seen look(const Box& box) const {
    if (!m_ready || !box.valid())
      return Seen::Unknown;
    {
      Points points;
      addBox(points, box, 0.0f, 0.0f, box.low[2], box.high[2]);
      if (!covered(m_scene, points, m_slack))
        return Seen::Box;
    }
    if (!m_picture.light[0] && !m_picture.light[1] && !m_picture.light[2])
      return !m_picture.mirror || reflectionHidden(box) ? Seen::Nothing : Seen::Reflection;
    const float down = std::max(-m_picture.light[2], 0.02f);
    const float height = std::max(box.high[2] - m_floor, 0.0f);
    // The horizontal way the sun carries the top of the box down to the floor.
    const float reach = std::min(height / down, 6000.0f);
    const float dx = m_picture.light[0] * reach, dy = m_picture.light[1] * reach;
    const float length = std::sqrt(dx * dx + dy * dy);
    const float size = std::max({box.high[0] - box.low[0], box.high[1] - box.low[1], 128.0f});
    const int parts = std::clamp(int(std::ceil(length / size)), 1, 6);
    for (int i = 0; i < parts; ++i) {
      // A slice of the swept volume: over this stretch, from the floor to the
      // height the sun's lowest ray still has. Steeper shadows lie inside.
      const float a = float(i) / float(parts), b = float(i + 1) / float(parts);
      const float top = box.high[2] - reach * a * down;
      Points points;
      addBox(points, box, dx * a, dy * a, std::min(box.low[2], m_floor), top);
      addBox(points, box, dx * b, dy * b, std::min(box.low[2], m_floor), top);
      if (!covered(m_scene, points, m_slack))
        return Seen::Shadow;
    }
    return !m_picture.mirror || reflectionHidden(box) ? Seen::Nothing : Seen::Reflection;
  }

private:
  struct Level { uint32_t offset, width, height; };
  struct Grid {
    std::vector<float> cells = std::vector<float>(GridCells * 3u / 2u);
    std::array<Level, 10> level = {};
    int count = 0;
    uint32_t width = 0, height = 0;
  };
  struct Points {
    float at[16][3];
    int count = 0;
  };

  static bool perspective(const float m[16]) {
    for (int i = 0; i < 16; ++i)
      if (!std::isfinite(m[i]))
        return false;
    return std::abs(m[3]) + std::abs(m[7]) + std::abs(m[11]) > 1.0e-3f;
  }

  static void addBox(Points& p, const Box& box, float dx, float dy, float low, float high) {
    for (int i = 0; i < 8; ++i) {
      float* at = p.at[p.count++];
      at[0] = ((i & 1) ? box.high[0] : box.low[0]) + dx;
      at[1] = ((i & 2) ? box.high[1] : box.low[1]) + dy;
      at[2] = (i & 4) ? high : low;
    }
  }

  // The rows of x, y and w (clip) of a view as a 3x3 with a translation.
  struct Affine {
    double m[3][3];
    double t[3];
  };
  static Affine split(const float v[16]) {
    static constexpr int column[3] = {0, 1, 3};
    Affine out;
    for (int c = 0; c < 3; ++c) {
      for (int r = 0; r < 3; ++r)
        out.m[r][c] = v[r * 4 + column[c]];
      out.t[c] = v[12 + column[c]];
    }
    return out;
  }
  static bool invert(const double a[3][3], double out[3][3]) {
    const double c00 = a[1][1] * a[2][2] - a[1][2] * a[2][1];
    const double c01 = a[1][2] * a[2][0] - a[1][0] * a[2][2];
    const double c02 = a[1][0] * a[2][1] - a[1][1] * a[2][0];
    const double det = a[0][0] * c00 + a[0][1] * c01 + a[0][2] * c02;
    if (!(std::abs(det) > 1.0e-9))
      return false;
    const double k = 1.0 / det;
    out[0][0] = c00 * k;
    out[1][0] = c01 * k;
    out[2][0] = c02 * k;
    out[0][1] = (a[0][2] * a[2][1] - a[0][1] * a[2][2]) * k;
    out[1][1] = (a[0][0] * a[2][2] - a[0][2] * a[2][0]) * k;
    out[2][1] = (a[0][1] * a[2][0] - a[0][0] * a[2][1]) * k;
    out[0][2] = (a[0][1] * a[1][2] - a[0][2] * a[1][1]) * k;
    out[1][2] = (a[0][2] * a[1][0] - a[0][0] * a[1][2]) * k;
    out[2][2] = (a[0][0] * a[1][1] - a[0][1] * a[1][0]) * k;
    return true;
  }
  static bool eyeOf(const float v[16], float eye[3]) {
    const Affine a = split(v);
    double inverse[3][3];
    if (!invert(a.m, inverse))
      return false;
    for (int c = 0; c < 3; ++c)
      eye[c] = float(-(a.t[0] * inverse[0][c] + a.t[1] * inverse[1][c] + a.t[2] * inverse[2][c]));
    return std::isfinite(eye[0]) && std::isfinite(eye[1]) && std::isfinite(eye[2]);
  }

  // (x w, y w, w) of the picture's view -> the same of the new view.
  bool relate() {
    const Affine from = split(m_picture.viewProj), to = split(m_view);
    double inverse[3][3];
    if (!invert(from.m, inverse))
      return false;
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c) {
        double sum = 0.0;
        for (int k = 0; k < 3; ++k)
          sum += inverse[r][k] * to.m[k][c];
        m_turn[r][c] = float(sum);
      }
    for (int c = 0; c < 3; ++c) {
      double shift = to.t[c];
      for (int r = 0; r < 3; ++r) {
        double k = 0.0;
        for (int i = 0; i < 3; ++i)
          k += inverse[r][i] * to.m[i][c];
        shift -= from.t[r] * k;
      }
      m_shift[c] = float(shift);
    }
    return true;
  }

  // Does any part of the picture move by more than a sliver of a cell?
  bool moved() const {
    for (float y : {-1.0f, 0.0f, 1.0f})
      for (float x : {-1.0f, 0.0f, 1.0f})
        for (float w : {200.0f, 1000.0f, 8000.0f}) {
          float c[3];
          for (int i = 0; i < 3; ++i)
            c[i] = w * (x * m_turn[0][i] + y * m_turn[1][i] + m_turn[2][i]) + m_shift[i];
          if (!(c[2] > 0.0f) || std::abs(c[2] - w) > w * 1.0e-3f + 0.05f)
            return true;
          if (std::abs(c[0] / c[2] - x) * 0.5f * float(m_picture.width) > 0.05f ||
              std::abs(c[1] / c[2] - y) * 0.5f * float(m_picture.height) > 0.05f)
            return true;
        }
    return false;
  }

  // The picture's surfaces where the new view sees them, on a grid of half
  // the size: four samples for a cell. What no surface reaches stays open,
  // and every cell takes the farthest of its neighbours. The mirrored world
  // stands as still as the other; a cell that shows no water moves with what
  // covers it there.
  void reproject(Grid& grid, bool water) {
    const uint32_t width = m_picture.width, height = m_picture.height;
    grid.width = (width + 1u) / 2u;
    grid.height = (height + 1u) / 2u;
    const uint32_t gridWidth = grid.width, gridHeight = grid.height;
    const size_t count = size_t(gridWidth) * gridHeight;
    std::fill_n(m_scratch.data(), count, 0.0f);
    const float halfWidth = 0.5f * float(gridWidth), halfHeight = 0.5f * float(gridHeight);
    for (uint32_t cy = 0; cy < height; ++cy) {
      const float y = 1.0f - (float(cy) + 0.5f) * 2.0f / float(height);
      const float bx = y * m_turn[1][0] + m_turn[2][0];
      const float by = y * m_turn[1][1] + m_turn[2][1];
      const float bw = y * m_turn[1][2] + m_turn[2][2];
      const float* row = cells() + size_t(cy) * width;
      const float* image = waterCells() + size_t(cy) * width;
      for (uint32_t cx = 0; cx < width; ++cx) {
        const float x = (float(cx) + 0.5f) * 2.0f / float(width) - 1.0f;
        const bool dry = water && image[cx] == 0.0f;
        const float w = water && !dry ? image[cx] : row[cx];
        const float to = w * (x * m_turn[0][2] + bw) + m_shift[2];
        if (!(to > 1.0f))
          continue;
        const float px = ((w * (x * m_turn[0][0] + bx) + m_shift[0]) / to + 1.0f) * halfWidth;
        const float py = (1.0f - (w * (x * m_turn[0][1] + by) + m_shift[1]) / to) * halfHeight;
        if (!(px >= 0.0f) || !(py >= 0.0f) || px >= float(gridWidth) || py >= float(gridHeight))
          continue;
        float& cell = m_scratch[size_t(uint32_t(py)) * gridWidth + uint32_t(px)];
        cell = std::max(cell, dry ? 1.0f : w >= Open ? Open : to);
      }
    }
    for (size_t i = 0; i < count; ++i)
      if (m_scratch[i] == 0.0f)
        m_scratch[i] = Open;
    for (uint32_t cy = 0; cy < gridHeight; ++cy) {
      const uint32_t y0 = cy ? cy - 1u : 0u, y1 = std::min(cy + 1u, gridHeight - 1u);
      for (uint32_t cx = 0; cx < gridWidth; ++cx) {
        const uint32_t x0 = cx ? cx - 1u : 0u, x1 = std::min(cx + 1u, gridWidth - 1u);
        float farthest = 0.0f;
        for (uint32_t y = y0; y <= y1; ++y)
          for (uint32_t x = x0; x <= x1; ++x)
            farthest = std::max(farthest, m_scratch[size_t(y) * gridWidth + x]);
        grid.cells[size_t(cy) * gridWidth + cx] = farthest;
      }
    }
  }

  static void buildLevels(Grid& grid) {
    grid.count = 1;
    grid.level[0] = {0u, grid.width, grid.height};
    size_t offset = size_t(grid.width) * grid.height;
    while (grid.count < int(grid.level.size())) {
      const Level& fine = grid.level[size_t(grid.count) - 1u];
      if (fine.width == 1u && fine.height == 1u)
        break;
      Level coarse = {uint32_t(offset), (fine.width + 1u) / 2u, (fine.height + 1u) / 2u};
      for (uint32_t y = 0; y < coarse.height; ++y)
        for (uint32_t x = 0; x < coarse.width; ++x) {
          const uint32_t x1 = std::min(2u * x + 1u, fine.width - 1u), y1 = std::min(2u * y + 1u, fine.height - 1u);
          const float* at = grid.cells.data() + fine.offset;
          grid.cells[offset + size_t(y) * coarse.width + x] =
              std::max(std::max(at[size_t(2u * y) * fine.width + 2u * x], at[size_t(2u * y) * fine.width + x1]),
                       std::max(at[size_t(y1) * fine.width + 2u * x], at[size_t(y1) * fine.width + x1]));
        }
      grid.level[size_t(grid.count++)] = coarse;
      offset += size_t(coarse.width) * coarse.height;
    }
  }

  // Every cell the points' hull can touch shows something nearer than all of
  // them. A hull outside the view is covered: nothing of it is drawn.
  bool covered(const Grid& grid, const Points& points, float slack) const {
    float x0 = INFINITY, x1 = -INFINITY, y0 = INFINITY, y1 = -INFINITY, nearest = INFINITY;
    for (int i = 0; i < points.count; ++i) {
      const float* p = points.at[i];
      const float w = p[0] * m_view[3] + p[1] * m_view[7] + p[2] * m_view[11] + m_view[15];
      if (!(w > 8.0f))
        return false; // beside or behind the eye
      const float x = (p[0] * m_view[0] + p[1] * m_view[4] + p[2] * m_view[8] + m_view[12]) / w;
      const float y = (p[0] * m_view[1] + p[1] * m_view[5] + p[2] * m_view[9] + m_view[13]) / w;
      x0 = std::min(x0, x);
      x1 = std::max(x1, x);
      y0 = std::min(y0, y);
      y1 = std::max(y1, y);
      nearest = std::min(nearest, w);
    }
    if (!(x1 >= -1.0f) || !(x0 <= 1.0f) || !(y1 >= -1.0f) || !(y0 <= 1.0f))
      return x0 <= x1; // off the screen (a NaN is never covered)
    const float left = (x0 * 0.5f + 0.5f) * float(grid.width) - slack;
    const float right = (x1 * 0.5f + 0.5f) * float(grid.width) + slack;
    const float top = (0.5f - y1 * 0.5f) * float(grid.height) - slack;
    const float bottom = (0.5f - y0 * 0.5f) * float(grid.height) + slack;
    Range range;
    range.x0 = uint32_t(std::clamp(left, 0.0f, float(grid.width - 1u)));
    range.x1 = uint32_t(std::clamp(right, 0.0f, float(grid.width - 1u)));
    range.y0 = uint32_t(std::clamp(top, 0.0f, float(grid.height - 1u)));
    range.y1 = uint32_t(std::clamp(bottom, 0.0f, float(grid.height - 1u)));
    int level = 0;
    while (level + 1 < grid.count && ((range.x1 >> level) - (range.x0 >> level) > 1u ||
                                        (range.y1 >> level) - (range.y0 >> level) > 1u))
      ++level;
    return nearer(grid, level, range.x0 >> level, range.x1 >> level, range.y0 >> level, range.y1 >> level,
                  range, nearest * 0.998f - 2.0f);
  }

  struct Range { uint32_t x0, x1, y0, y1; };

  static bool nearer(const Grid& grid, int level, uint32_t x0, uint32_t x1, uint32_t y0, uint32_t y1, const Range& range, float nearest) {
    const Level& at = grid.level[size_t(level)];
    for (uint32_t y = y0; y <= y1; ++y)
      for (uint32_t x = x0; x <= x1; ++x) {
        if (grid.cells[at.offset + size_t(y) * at.width + x] < nearest)
          continue;
        if (level == 0)
          return false;
        const int next = level - 1;
        const uint32_t cx0 = std::max(2u * x, range.x0 >> next), cx1 = std::min(2u * x + 1u, range.x1 >> next);
        const uint32_t cy0 = std::max(2u * y, range.y0 >> next), cy1 = std::min(2u * y + 1u, range.y1 >> next);
        if (!nearer(grid, next, cx0, cx1, cy0, cy1, range, nearest))
          return false;
      }
    return true;
  }

  // The stretch of water between the eye and the box's image under it.
  bool reflectionHidden(const Box& box) const {
    const float height = m_picture.mirrorHeight;
    if (!(box.high[2] > height) || !(m_eye[2] > height))
      return true;
    if (m_picture.mirror == 2u) {
      // Its image stands upside down under the water, for the same eye. The
      // waves move it by a few pixels.
      Points points;
      addBox(points, box, 0.0f, 0.0f, 2.0f * height - box.high[2], 2.0f * height - std::max(box.low[2], height));
      if (covered(m_water, points, (m_moved ? 1.0f : 2.0f) + m_slack))
        return true;
    }
    const float rise = box.high[2] - height;
    const float share = rise / (m_eye[2] - height + rise);
    // The image of a point runs from under it (height 0) towards the eye (its
    // top). In pieces: one hull of the whole way would cover half the picture.
    // The waves move the image a little: half a tile of water around it.
    const int parts = 4;
    for (int i = 0; i < parts; ++i) {
      const float a = share * float(i) / parts, b = share * float(i + 1) / parts;
      Points points;
      for (float s : {a, b})
        for (int k = 0; k < 4; ++k) {
          float* at = points.at[points.count++];
          const float x = (k & 1) ? box.high[0] : box.low[0], y = (k & 2) ? box.high[1] : box.low[1];
          at[0] = x + (m_eye[0] - x) * s + ((k & 1) ? 64.0f : -64.0f);
          at[1] = y + (m_eye[1] - y) * s + ((k & 2) ? 64.0f : -64.0f);
          at[2] = height;
        }
      if (!covered(m_scene, points, m_slack))
        return false;
    }
    return true;
  }

  Picture m_picture;
  bool m_hasPicture = false, m_ready = false, m_moved = false;
  float m_view[16] = {}, m_eye[3] = {}, m_floor = 0.0f, m_slack = 0.0f;
  float m_turn[3][3] = {}, m_shift[3] = {};
  Grid m_scene, m_water;
  std::vector<float> m_source, m_scratch;
};

} // namespace warvk::occlusion
