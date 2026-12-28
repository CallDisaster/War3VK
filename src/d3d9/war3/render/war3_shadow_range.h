// war3_shadow_range.h - how far from the eye the sun's shadows reach
//
// The setting (4000 by default) was chosen for the game's usual camera, 1650
// from what it looks at. A map or a player that raises the camera moves the
// ground away from the eye: at 3200 the upper half of the picture is beyond
// it, at 5000 all of it, and with it every shadow (measured 12-29; the
// casters were all there). So the range grows with the camera, as far as the
// ground in the picture goes, and in no usual view does it change.
#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace dxvk::war3::render {

struct ShadowRangeView {
  float eyeZ = 0.0f;
  float ground = 0.0f;   // height of the ground in the middle of the picture
  float forwardZ = 0.0f; // z of the view direction (unit length)
  // z of the highest and lowest edge of the picture, per unit of view depth.
  float edgeZ = 0.0f;
};

// The range this view needs, which may be less than the setting `base`.
inline float ShadowRangeNeeded(const ShadowRangeView& v, float base) {
  constexpr float Usual = 4000.0f;  // the setting's default
  constexpr float Relief = 256.0f;  // the ground may lie lower further back
  constexpr float Beyond = 1.6f;    // past the middle of the picture, when its far edge is the horizon
  constexpr float Flattest = 0.1736f; // sin 10 degrees: a level view looks at no ground
  constexpr float Most = 24000.0f;
  const float height = v.eyeZ - v.ground;
  if (!(base > 0.0f) || !std::isfinite(height) || !std::isfinite(v.edgeZ) || !std::isfinite(v.forwardZ) || height <= 0.0f)
    return base;
  const float middle = height / std::max(-v.forwardZ, Flattest);
  float needed = middle * Beyond;
  if (v.edgeZ < 0.0f)
    needed = std::min(needed, (height + Relief) / -v.edgeZ * 1.08f);
  // Who set less than the default wants less of it from up there too.
  needed *= std::min(base / Usual, 1.0f);
  return std::min(needed, std::max(base, Most));
}

// Never less than the setting, and in steps of 15 %: each one changes the size
// of the shadow maps' texels.
class ShadowRangeSteps {
public:
  float follow(float needed, float base) {
    if (!(base > 0.0f) || !(needed > 0.0f))
      return base;
    constexpr float Step = 1.15f;
    const float want = needed / base;
    const float scale = std::pow(Step, float(m_step));
    if (want > scale || want * Step * 1.05f < scale)
      m_step = std::max(int(std::ceil(std::log(want) / std::log(Step) - 1.0e-3f)), 0);
    return base * std::pow(Step, float(m_step));
  }

private:
  int m_step = 0;
};

} // namespace dxvk::war3::render
