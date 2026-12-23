#include "../war3_water_flow.h"
#include "../../platform/war3_proxy_diag_block.h"
#include <cstdio>
#include <limits>

using dxvk::war3::render::WaterFlow;
using dxvk::war3::render::WaterFlowTurn;
namespace {
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); return false; } } while (0)
struct P { float x, y; };
bool closeTo(float a, float b, float e = 1e-2f) { return std::fabs(a - b) <= e; }

// As in the shaders: into the turned frame, and a slope back out of it.
P into(const WaterFlowTurn& t, P p) {
  return {p.x * t.cosine + p.y * t.sine + t.x, p.y * t.cosine - p.x * t.sine + t.y};
}
P out(const WaterFlowTurn& t, P v) { return {v.x * t.cosine - v.y * t.sine, v.x * t.sine + v.y * t.cosine}; }

bool flow() {
  WaterFlow f(15.0f);
  WaterFlowTurn t = f.turn(15.0f, 3000.0f, -2000.0f);
  CHECK(t.cosine == 1.0f && t.sine == 0.0f && t.x == 0.0f && t.y == 0.0f); // as before the dial
  // A wave that runs towards 15 degrees in the shader runs towards the dial's direction on the ground.
  const float r = 3.14159265f / 180.0f;
  for (float d : {0.0f, 90.0f, 137.0f, 180.0f, 270.0f, 359.0f}) {
    WaterFlow g(15.0f);
    const P way = out(g.turn(d, 0, 0), {std::cos(15 * r), std::sin(15 * r)});
    CHECK(closeTo(way.x, std::cos(d * r), 1e-5f) && closeTo(way.y, std::sin(d * r), 1e-5f));
  }
  // Saved in the settings: no offset, the same picture in every game.
  WaterFlow saved(15.0f);
  t = saved.turn(90.0f, 5000.0f, 4000.0f);
  CHECK(t.x == 0.0f && t.y == 0.0f && t.sine > 0.9f);
  // Dragged: the water in the middle of the view stays where it is.
  const P centre{-4200.0f, 3100.0f};
  P before = into(f.turn(15.0f, centre.x, centre.y), centre);
  for (int i = 1; i <= 720; ++i) {
    const P now = into(f.turn(float((15 + i) % 360), centre.x, centre.y), centre);
    CHECK(closeTo(now.x, before.x, 0.5f) && closeTo(now.y, before.y, 0.5f));
  }
  // Back at the start after two rounds, as far as it moved at all.
  t = f.turn(15.0f, centre.x, centre.y);
  CHECK(t.cosine == 1.0f && t.sine == 0.0f && closeTo(t.x, 0, 1.0f) && closeTo(t.y, 0, 1.0f));
  t = f.turn(std::numeric_limits<float>::quiet_NaN(), centre.x, centre.y);
  CHECK(t.cosine == 1.0f && t.sine == 0.0f);
  t = f.turn(200.0f, std::numeric_limits<float>::infinity(), 0.0f);
  CHECK(std::isfinite(t.x) && std::isfinite(t.y));
  return true;
}

// The fields the codec carries, as War3WaterSettings (d3d9_war3_settings.h).
struct Water {
  float shadowFadeStart = 24, shadowFadeEnd = 72, surfaceShadow = 0.3f;
  bool surfaceEnabled = true;
  float reflection = 0.6f, modelReflection = 0.5f, specular = 1, waveScale = 1, waveSpeed = 1, flowDirection = 15, clarity = 0.5f;
  int inPlace = 2;
  float style = 1, depthColor = 1, foam = 1, refraction = 1, caustics = 1;
};

bool words() {
  using namespace warvk::diag;
  Water s, d;
  CHECK(d.flowDirection == 15.0f && d.waveSpeed == 1.0f);
  s.flowDirection = 271.5f;
  s.waveSpeed = 2.25f;
  WaterWords w = EncodeWater(s);
  DecodeWater(d, w);
  CHECK(d.flowDirection == 271.5f && d.waveSpeed == 2.25f);
  w[0] &= ~WaterFlowPresent; // a d3d9.dll before the dial wrote 0 here
  w[15] = 0;
  DecodeWater(d, w);
  CHECK(d.flowDirection == 15.0f && d.waveSpeed == 2.25f);
  w = EncodeWater(s);
  for (float bad : {-1.0f, 360.5f, std::numeric_limits<float>::quiet_NaN()}) {
    w[15] = FloatWord(bad);
    DecodeWater(d, w);
    CHECK(d.flowDirection == 15.0f);
  }
  // The mirrored models: off is a setting, not a missing word.
  s.modelReflection = 0.0f;
  w = EncodeWater(s);
  DecodeWater(d, w);
  CHECK(d.modelReflection == 0.0f && d.flowDirection == 271.5f);
  w[0] &= ~WaterModelsPresent; // a d3d9.dll before the mirror wrote 0 here
  DecodeWater(d, w);
  CHECK(d.modelReflection == 0.5f && d.flowDirection == 271.5f);
  w = EncodeWater(s);
  for (float bad : {-0.1f, 1.5f, std::numeric_limits<float>::quiet_NaN()}) {
    w[16] = FloatWord(bad);
    DecodeWater(d, w);
    CHECK(d.modelReflection == 0.5f);
  }
  return true;
}
} // namespace

int main() {
  const bool ok = flow() && words();
  std::printf("water flow: %s\n", ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}
