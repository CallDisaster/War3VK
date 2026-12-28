// The shadow range over the views a player can take: unchanged at the usual
// camera distance, past the ground of the picture when it is raised, steady
// while the camera moves a little.
#include "../war3_shadow_range.h"

#include <cstdio>

using namespace dxvk::war3::render;

namespace {
int failures = 0;
void check(bool ok, const char* what, float a, float b) {
  if (ok) return;
  std::printf("FAILED %s (%g, %g)\n", what, double(a), double(b));
  ++failures;
}
constexpr float Deg = 0.01745329252f;
constexpr float HalfFov = 17.157f * Deg; // half of 0.4902613 * 70 degrees

ShadowRangeView view(float distance, float pitch, float ground) {
  ShadowRangeView v;
  v.ground = ground;
  v.eyeZ = ground + distance * std::sin(pitch * Deg);
  v.forwardZ = -std::sin(pitch * Deg);
  v.edgeZ = v.forwardZ + std::tan(HalfFov) * std::cos(pitch * Deg);
  return v;
}
// View depth of the farthest ground in the picture; infinite with a horizon.
float farthest(float distance, float pitch) {
  const float top = pitch * Deg - HalfFov;
  return top > 0.0f ? distance * std::sin(pitch * Deg) / std::sin(top) * std::cos(HalfFov) : INFINITY;
}
} // namespace

int main() {
  for (float ground : {-500.0f, 0.0f, 700.0f}) {
    for (float pitch = 0.0f; pitch <= 90.0f; pitch += 1.0f)
      for (float distance = 100.0f; distance <= 2400.0f; distance += 50.0f)
        check(ShadowRangeNeeded(view(distance, pitch, ground), 4000.0f) <= 4000.0f, "usual views keep the setting", distance, pitch);
    for (float pitch = 35.0f; pitch <= 90.0f; pitch += 1.0f)
      for (float distance = 1000.0f; distance <= 9000.0f; distance += 100.0f) {
        const float range = ShadowRangeNeeded(view(distance, pitch, ground), 4000.0f);
        check(range >= 0.999f * std::min({farthest(distance, pitch), 1.6f * distance, 24000.0f}), "the ground of the picture is within it", distance, pitch);
        check(range <= std::max(4000.0f, 1.61f * distance), "and it does not run away", distance, pitch);
      }
  }
  // Looking up, or from under the ground, or with nonsense: the setting.
  for (float pitch : {-5.0f, -40.0f})
    check(ShadowRangeNeeded(view(1650.0f, pitch, 0.0f), 4000.0f) <= 4000.0f, "looking up", pitch, 0.0f);
  ShadowRangeView odd = view(5000.0f, 56.0f, 0.0f);
  odd.ground = NAN;
  check(ShadowRangeNeeded(odd, 4000.0f) == 4000.0f, "no ground known", 0.0f, 0.0f);
  // A smaller setting stays smaller in proportion, a larger one is kept.
  const float full = ShadowRangeNeeded(view(6000.0f, 56.0f, 0.0f), 4000.0f);
  check(std::abs(ShadowRangeNeeded(view(6000.0f, 56.0f, 0.0f), 2000.0f) - full * 0.5f) < 1.0f, "half the setting, half the range", full, 0.0f);
  check(ShadowRangeNeeded(view(3500.0f, 56.0f, 0.0f), 8000.0f) <= 8000.0f, "a large setting is enough", 0.0f, 0.0f);

  // Zooming out and in again: covers at each moment, few steps, none from a tremble.
  ShadowRangeSteps steps;
  int changes = 0;
  float last = 4000.0f;
  const auto at = [&](float distance) {
    const float needed = ShadowRangeNeeded(view(distance, 56.0f, 0.0f), 4000.0f);
    const float range = steps.follow(needed, 4000.0f);
    check(range >= needed * 0.999f && (range == 4000.0f || range <= needed * 1.45f), "a step holds what is needed", range, needed);
    changes += range != last;
    last = range;
  };
  for (float d = 1650.0f; d <= 6500.0f; d += 5.0f) at(d);
  check(changes <= 7, "steps while zooming out", float(changes), 0.0f);
  for (float d = 6500.0f; d >= 1650.0f; d -= 5.0f) at(d);
  check(last == 4000.0f, "back to the setting", last, 0.0f);
  for (float d = 2000.0f; d <= 6500.0f; d += 61.0f) {
    at(d);
    changes = 0;
    for (int i = 0; i < 40; ++i) at(d + (i % 2 ? 15.0f : -15.0f));
    check(changes <= 1, "a trembling camera", float(changes), d);
  }
  std::printf("shadow range: %s\n", failures ? "FAILED" : "ok");
  return failures ? 1 : 0;
}
