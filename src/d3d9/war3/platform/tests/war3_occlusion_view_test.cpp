// The oracle is a ray cast of the same scene, pixel by pixel: whatever the
// view calls hidden must not show in one pixel - the object, a shadow it
// throws or its image in the water.
#include "../war3_occlusion_view.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <thread>

using namespace warvk::occlusion;

namespace {
std::atomic<int> failures{0};
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

struct Vec { float x, y, z; };
Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec operator*(Vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec normal(Vec a) { return a * (1.0f / std::sqrt(dot(a, a))); }

struct Camera {
  Vec eye, forward, right, up;
  float sx, sy; // projection scale
  float m[16];
  Camera(Vec e, Vec target, float s = 1.0f) : eye(e) {
    forward = normal(target - e);
    right = normal(cross(forward, {0, 0, 1}));
    up = cross(right, forward);
    sy = 1.5f * s;
    sx = sy * 9.0f / 16.0f;
    const float n = 16.0f, f = 10000.0f, a = f / (f - n), b = -n * f / (f - n);
    const Vec axis[3] = {right, up, forward};
    float view[3][4];
    for (int c = 0; c < 3; ++c) {
      view[c][0] = axis[c].x; view[c][1] = axis[c].y; view[c][2] = axis[c].z; view[c][3] = -dot(axis[c], e);
    }
    for (int r = 0; r < 4; ++r) {
      m[r * 4 + 0] = view[0][r] * sx;
      m[r * 4 + 1] = view[1][r] * sy;
      m[r * 4 + 2] = view[2][r] * a + (r == 3 ? b : 0.0f);
      m[r * 4 + 3] = view[2][r];
    }
  }
  Vec ray(float x, float y) const { return forward + right * (x / sx) + up * (y / sy); } // w = 1 per unit
};

bool hit(const Box& b, Vec from, Vec way, float& t) {
  float lo = 0.0f, hi = 1.0e30f;
  const float o[3] = {from.x, from.y, from.z}, d[3] = {way.x, way.y, way.z};
  for (int a = 0; a < 3; ++a) {
    if (std::abs(d[a]) < 1.0e-9f) {
      if (o[a] < b.low[a] || o[a] > b.high[a]) return false;
      continue;
    }
    float p = (b.low[a] - o[a]) / d[a], q = (b.high[a] - o[a]) / d[a];
    if (p > q) std::swap(p, q);
    lo = std::max(lo, p);
    hi = std::min(hi, q);
  }
  t = lo;
  return lo <= hi && hi > 0.0f;
}

struct Scene {
  std::vector<Box> boxes; // the ground (z 0) is separate
  float ground = 0.0f;
  // Distance (w) and what is there: -2 sky, -1 ground, else the box.
  float cast(Vec from, Vec way, int& what) const {
    float best = Open;
    what = -2;
    if (way.z < 0.0f && from.z > ground) {
      best = (ground - from.z) / way.z;
      what = -1;
    }
    for (int i = 0; i < int(boxes.size()); ++i) {
      float t;
      if (hit(boxes[size_t(i)], from, way, t) && t < best) {
        best = t;
        what = i;
      }
    }
    return best;
  }
};

constexpr uint32_t Width = 256, Height = 144, Fine = 2; // pixels in a cell
struct Rendered { std::vector<float> depth; std::vector<int> what; };
Rendered render(const Scene& scene, const Camera& c) {
  Rendered out;
  const uint32_t w = Width * Fine, h = Height * Fine;
  out.depth.resize(size_t(w) * h);
  out.what.resize(size_t(w) * h);
  for (uint32_t y = 0; y < h; ++y)
    for (uint32_t x = 0; x < w; ++x) {
      const Vec way = c.ray((float(x) + 0.5f) * 2.0f / float(w) - 1.0f, 1.0f - (float(y) + 0.5f) * 2.0f / float(h));
      const size_t at = size_t(y) * w + x;
      out.depth[at] = scene.cast(c.eye, way, out.what[at]);
    }
  return out;
}

void reduce(const Rendered& r, float* cells) {
  for (uint32_t y = 0; y < Height; ++y)
    for (uint32_t x = 0; x < Width; ++x) {
      float far = 0.0f;
      for (uint32_t j = 0; j < Fine; ++j)
        for (uint32_t i = 0; i < Fine; ++i)
          far = std::max(far, r.depth[size_t(y * Fine + j) * Width * Fine + x * Fine + i]);
      cells[size_t(y) * Width + x] = far;
    }
}

// What the mirrored picture shows where the water can be seen, as the host's
// shader works it out: nothing (0) where the plane lies behind the scene.
void reduceWater(const Scene& scene, const Camera& c, const Rendered& r, float height, float* cells) {
  float plane[3] = {};
  CHECK(PlaneInverseW(c.m, height, plane));
  for (uint32_t y = 0; y < Height; ++y)
    for (uint32_t x = 0; x < Width; ++x) {
      float far = 0.0f;
      for (uint32_t j = 0; j < Fine; ++j)
        for (uint32_t i = 0; i < Fine; ++i) {
          const uint32_t px = x * Fine + i, py = y * Fine + j;
          const float nx = (float(px) + 0.5f) * 2.0f / float(Width * Fine) - 1.0f;
          const float ny = 1.0f - (float(py) + 0.5f) * 2.0f / float(Height * Fine);
          const float inverse = plane[0] * nx + plane[1] * ny + plane[2];
          if (!(inverse > 0.0f)) continue;
          const float w = 1.0f / inverse;
          if (r.depth[size_t(py) * Width * Fine + px] < w * 0.99f - 2.0f) continue;
          const Vec way = c.ray(nx, ny);
          CHECK(std::abs(c.eye.z + way.z * w - height) < 0.02f * w);
          int image;
          const float on = scene.cast(c.eye + way * w + Vec{0, 0, 0.01f}, {way.x, way.y, -way.z}, image);
          far = std::max(far, on >= Open ? Open : w + on);
        }
      cells[size_t(y) * Width + x] = far;
    }
}

struct Tally {
  int hidden = 0, asked = 0, wrong = 0, shadow = 0, mirrored = 0;
  void add(const Tally& t) {
    hidden += t.hidden; asked += t.asked; wrong += t.wrong; shadow += t.shadow; mirrored += t.mirrored;
  }
};

// Every pixel of `seen`: is it a hidden box, in the shadow of one, or water
// that shows one?
void judge(const Scene& scene, const Camera& c, const Rendered& seen, const std::vector<char>& hidden,
    const Picture& picture, Tally& tally, int step) {
  const uint32_t w = Width * Fine, h = Height * Fine;
  std::vector<int> list;
  for (int i = 0; i < int(hidden.size()); ++i)
    if (hidden[size_t(i)]) list.push_back(i);
  const Vec sun = Vec{picture.light[0], picture.light[1], picture.light[2]} * -1.0f;
  for (uint32_t y = 0; y < h; y += uint32_t(step))
    for (uint32_t x = 0; x < w; x += uint32_t(step)) {
      const size_t at = size_t(y) * w + x;
      const int what = seen.what[at];
      if (what >= 0 && hidden[size_t(what)]) ++tally.wrong;
      if (what == -2) continue;
      const Vec way = c.ray((float(x) + 0.5f) * 2.0f / float(w) - 1.0f, 1.0f - (float(y) + 0.5f) * 2.0f / float(h));
      const Vec p = c.eye + way * (seen.depth[at] * 0.9999f);
      for (int i : list) {
        float t;
        if (i != what && hit(scene.boxes[size_t(i)], p, sun, t)) ++tally.shadow;
      }
      if (picture.mirror && c.eye.z > picture.mirrorHeight && way.z < 0.0f) {
        const float t = (picture.mirrorHeight - c.eye.z) / way.z;
        if (t < seen.depth[at] && !list.empty()) { // the water's plane is in front of what lies there
          const Vec q = c.eye + way * t;
          int image;
          scene.cast(q + Vec{0, 0, 0.01f}, {way.x, way.y, -way.z}, image);
          if (image >= 0 && hidden[size_t(image)]) ++tally.mirrored;
        }
      }
    }
}

// With `bridges` a third of it hangs in the air, and the wall too: the water
// under them shows what they hide.
Scene town(std::mt19937& random, int count, bool bridges) {
  std::uniform_real_distribution<float> at(-3500.0f, 3500.0f), side(24.0f, 420.0f), tall(20.0f, 500.0f);
  Scene scene;
  for (int i = 0; i < count; ++i) {
    const float x = at(random), y = at(random) + 2500.0f, sx = side(random), sy = side(random);
    const float z = i % 3 ? tall(random) * 0.25f : tall(random), lift = bridges && i % 3 == 0 ? 160.0f : 0.0f;
    scene.boxes.push_back({{x, y, lift}, {x + sx, y + sy, z + lift}});
  }
  scene.boxes.push_back({{-2600.0f, 900.0f, bridges ? 130.0f : 0.0f}, {1500.0f, 980.0f, 900.0f}}); // a wall
  return scene;
}

void flat(const Camera& c, uint32_t frame, float z, float sunX, float sunY, float sunZ, Picture& p) {
  p = {};
  p.frame = frame;
  p.width = Width;
  p.height = Height;
  const Vec l = normal({sunX, sunY, sunZ});
  p.light[0] = l.x; p.light[1] = l.y; p.light[2] = l.z;
  p.mirror = z > 0.0f;
  p.mirrorHeight = z;
  std::memcpy(p.viewProj, c.m, sizeof(p.viewProj));
}

struct Result { Tally still, moving, water, waterMoving, glass, glassMoving, blind, dark; };
void rounds(int first, int last, Result& result) {
  std::mt19937 random(20261228u + uint32_t(first));
  std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
  Tally& still = result.still;
  Tally& moving = result.moving;
  for (int round = first; round < last; ++round) {
    Scene scene = town(random, round % 4 == 1 ? 90 : 220, round % 4 == 1);
    const float z = round % 3 == 0 ? 60.0f : round % 3 == 1 ? 220.0f : 900.0f;
    const Vec eye = {unit(random) * 300.0f, -900.0f + unit(random) * 200.0f, z};
    Camera c(eye, {unit(random) * 500.0f, 2500.0f, z * (round % 3 == 2 ? 0.1f : 0.9f)});
    Picture picture;
    flat(c, 1, round % 2 ? 40.0f : 0.0f, unit(random), unit(random), round % 4 == 3 ? -0.15f : -1.0f, picture);
    View view;
    const Rendered now = render(scene, c);
    reduce(now, view.cells());
    CHECK(view.accept(picture));
    CHECK(view.prepare(c.m, 0.0f));
    CHECK(!view.cameraMoved());
    std::vector<char> hidden;
    for (const Box& b : scene.boxes) {
      hidden.push_back(view.hides(b));
      ++still.asked;
      still.hidden += hidden.back();
    }
    judge(scene, c, now, hidden, picture, still, 3);

    // The same with the water's own grid: never fewer, and still none wrong.
    View deep;
    Picture reflected = picture;
    if (picture.mirror) {
      reflected.mirror = 2;
      std::copy_n(view.cells(), size_t(Width) * Height, deep.cells());
      reduceWater(scene, c, now, picture.mirrorHeight, deep.waterCells());
      CHECK(deep.accept(reflected) && deep.prepare(c.m, 0.0f));
      std::vector<char> more;
      for (const Box& b : scene.boxes) {
        more.push_back(deep.hides(b));
        ++result.water.asked;
        result.water.hidden += more.back();
      }
      for (size_t i = 0; i < more.size(); ++i) CHECK(more[i] >= hidden[i]);
      judge(scene, c, now, more, reflected, result.water, 3);
    }

    // Without shadows: never fewer.
    {
      View noon;
      Picture dark = picture;
      dark.light[0] = dark.light[1] = dark.light[2] = 0.0f;
      std::copy_n(view.cells(), size_t(Width) * Height, noon.cells());
      CHECK(noon.accept(dark) && noon.prepare(c.m, 0.0f));
      std::vector<char> more;
      for (const Box& b : scene.boxes) {
        more.push_back(noon.hides(b));
        ++result.dark.asked;
        result.dark.hidden += more.back();
      }
      for (size_t i = 0; i < more.size(); ++i) CHECK(more[i] >= hidden[i]);
      judge(scene, c, now, more, dark, result.dark, 3);
    }

    // Every sixth box is seen through: it writes its depth all the same, and
    // what stands behind it shows. Once with its cells opened and once without.
    Scene rest;
    std::vector<Box> glass;
    rest.boxes.clear();
    for (size_t i = 0; i < scene.boxes.size(); ++i)
      (i % 6 == 0 || i + 1 == scene.boxes.size() ? glass : rest.boxes).push_back(scene.boxes[i]);
    View clear, blind;
    std::copy_n(view.cells(), size_t(Width) * Height, clear.cells());
    std::copy_n(view.cells(), size_t(Width) * Height, blind.cells());
    Picture plain = picture;
    plain.mirror = 0;
    for (const Box& b : glass) {
      Cells at;
      if (CellsOf(plain, b, at)) OpenCells(plain, at, clear.cells(), false);
    }
    const Rendered through = render(rest, c);
    const auto ask = [&](View& of, const Camera& from, const Rendered& seen, Tally& tally) {
      CHECK(of.hasPicture() || of.accept(plain));
      CHECK(of.prepare(from.m, 0.0f));
      std::vector<char> gone;
      for (const Box& b : rest.boxes) {
        gone.push_back(of.hides(b));
        ++tally.asked;
        tally.hidden += gone.back();
      }
      judge(rest, from, seen, gone, plain, tally, 3);
    };
    ask(clear, c, through, result.glass);
    ask(blind, c, through, result.blind);

    // The camera has moved since: forward, aside, turned.
    const float far = round % 2 ? 60.0f : 15.0f;
    Camera next(eye + Vec{unit(random) * far, unit(random) * far, unit(random) * far * 0.3f},
        {unit(random) * 40.0f + 500.0f * unit(random) * 0.1f, 2500.0f, z * (round % 3 == 2 ? 0.1f : 0.9f)});
    if (round % 4 == 3) { // a cut to another place: anything may be answered but nothing wrong
      next = Camera({eye.x + 1800.0f, eye.y + 1500.0f, z + 300.0f}, {0.0f, 2500.0f, 0.0f});
    }
    CHECK(view.prepare(next.m, 0.0f));
    CHECK(view.cameraMoved());
    hidden.clear();
    for (const Box& b : scene.boxes) {
      hidden.push_back(view.hides(b));
      ++moving.asked;
      moving.hidden += hidden.back();
    }
    ask(clear, next, render(rest, next), result.glassMoving);
    const Rendered later = render(scene, next);
    judge(scene, next, later, hidden, picture, moving, 3);
    if (picture.mirror) {
      CHECK(deep.prepare(next.m, 0.0f) && deep.cameraMoved());
      std::vector<char> more;
      for (const Box& b : scene.boxes) {
        more.push_back(deep.hides(b));
        ++result.waterMoving.asked;
        result.waterMoving.hidden += more.back();
      }
      judge(scene, next, later, more, reflected, result.waterMoving, 3);
    }
  }
}
} // namespace

int main() {
  constexpr int Threads = 4, Rounds = 3;
  Result results[Threads];
  std::vector<std::thread> threads;
  for (int i = 0; i < Threads; ++i)
    threads.emplace_back([&results, i] { rounds(i * Rounds, (i + 1) * Rounds, results[i]); });
  Tally still, moving, water, waterMoving, glass, glassMoving, blind, dark;
  for (int i = 0; i < Threads; ++i) {
    threads[size_t(i)].join();
    still.add(results[i].still);
    moving.add(results[i].moving);
    water.add(results[i].water);
    waterMoving.add(results[i].waterMoving);
    glass.add(results[i].glass);
    glassMoving.add(results[i].glassMoving);
    blind.add(results[i].blind);
    dark.add(results[i].dark);
  }
  std::printf("still: %d of %d hidden, pixels wrong %d, shadow %d, mirrored %d\n", still.hidden, still.asked,
      still.wrong, still.shadow, still.mirrored);
  std::printf("moved: %d of %d hidden, pixels wrong %d, shadow %d, mirrored %d\n", moving.hidden, moving.asked,
      moving.wrong, moving.shadow, moving.mirrored);
  std::printf("water grid: %d of %d hidden, pixels wrong %d, shadow %d, mirrored %d\n", water.hidden, water.asked,
      water.wrong, water.shadow, water.mirrored);
  std::printf("water grid, moved: %d of %d hidden, pixels wrong %d, shadow %d, mirrored %d\n", waterMoving.hidden,
      waterMoving.asked, waterMoving.wrong, waterMoving.shadow, waterMoving.mirrored);
  const auto say = [](const char* what, const Tally& t) {
    std::printf("%s: %d of %d hidden, pixels wrong %d, shadow %d\n", what, t.hidden, t.asked, t.wrong, t.shadow);
  };
  say("glass", glass);
  say("glass, moved", glassMoving);
  say("glass taken for a wall", blind);
  say("no shadows", dark);
  CHECK(glass.hidden > glass.asked / 20 && glass.wrong == 0 && glass.shadow == 0);
  CHECK(glassMoving.wrong == 0 && glassMoving.shadow == 0);
  CHECK(blind.wrong > 0); // the test can tell
  CHECK(dark.wrong == 0 && dark.hidden > still.hidden);
  CHECK(water.hidden > water.asked / 4 && waterMoving.hidden > waterMoving.asked / 8);
  CHECK(water.wrong == 0 && water.shadow == 0 && water.mirrored == 0);
  CHECK(waterMoving.wrong == 0 && waterMoving.shadow == 0 && waterMoving.mirrored == 0);
  CHECK(still.hidden > still.asked / 4);
  CHECK(still.wrong == 0 && still.shadow == 0 && still.mirrored == 0);
  CHECK(moving.hidden > moving.asked / 8);
  CHECK(moving.wrong == 0 && moving.shadow == 0 && moving.mirrored == 0);

  // A bridge hides a tower behind it; the water under the bridge shows it.
  {
    Scene scene;
    scene.boxes.push_back({{-2500.0f, 600.0f, 150.0f}, {2500.0f, 640.0f, 1200.0f}});
    scene.boxes.push_back({{-60.0f, 1800.0f, 200.0f}, {60.0f, 1900.0f, 500.0f}});
    const Camera camera({0.0f, 0.0f, 400.0f}, {0.0f, 1000.0f, 300.0f});
    View view;
    Picture picture;
    flat(camera, 1, 0.0f, 0, 0, -1, picture);
    reduce(render(scene, camera), view.cells());
    CHECK(view.accept(picture) && view.prepare(camera.m, 0.0f) && view.hides(scene.boxes[1]));
    picture.mirror = 1;
    picture.mirrorHeight = 40.0f;
    CHECK(view.accept(picture) && view.prepare(camera.m, 0.0f) && !view.hides(scene.boxes[1]));
    CHECK(!view.hides(scene.boxes[0]));
    // With the water's grid too, until something under the bridge covers it.
    picture.mirror = 2;
    const Rendered seen = render(scene, camera);
    reduceWater(scene, camera, seen, 40.0f, view.waterCells());
    CHECK(view.accept(picture) && view.prepare(camera.m, 0.0f));
    CHECK(view.look(scene.boxes[1]) == View::Seen::Reflection);
    Scene closed = scene;
    closed.boxes.push_back({{-2500.0f, 1200.0f, 0.0f}, {2500.0f, 1240.0f, 420.0f}});
    const Rendered wall = render(closed, camera);
    reduce(wall, view.cells());
    reduceWater(closed, camera, wall, 40.0f, view.waterCells());
    CHECK(view.accept(picture) && view.prepare(camera.m, 0.0f) && view.hides(scene.boxes[1]));
    picture.mirror = 1;
    CHECK(view.accept(picture) && view.prepare(camera.m, 0.0f) && !view.hides(scene.boxes[1]));
  }

  // Refusals: no picture, a parallel view, broken boxes, a wrong size.
  View empty;
  Camera c({0, 0, 500}, {0, 1000, 0});
  CHECK(!empty.prepare(c.m, 0.0f) && !empty.hides({{0, 0, 0}, {1, 1, 1}}));
  Picture p;
  flat(c, 1, 0.0f, 0, 0, -1, p);
  std::fill_n(empty.cells(), GridCells, 10.0f);
  CHECK(empty.accept(p) && empty.prepare(c.m, 0.0f));
  CHECK(empty.hides({{-10, 900, 0}, {10, 950, 40}}));
  CHECK(!empty.hides({{-10, 900, 40}, {10, 950, 0}}));
  CHECK(!empty.hides({{-10, NAN, 0}, {10, 950, 40}}));
  CHECK(!empty.hides({{-10, -900, 0}, {10, 950, 40}})); // around the eye
  std::fill_n(empty.cells(), GridCells, Open);
  CHECK(empty.accept(p) && empty.prepare(c.m, 0.0f) && !empty.hides({{-10, 900, 0}, {10, 950, 40}}));
  float parallel[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  CHECK(!empty.prepare(parallel, 0.0f) && !empty.hides({{-10, 900, 0}, {10, 950, 40}}));
  p.width = 400;
  CHECK(!empty.accept(p));
  if (failures) std::printf("%d failed\n", failures.load());
  return failures ? 1 : 0;
}
