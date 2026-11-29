// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
#include "wlc_point.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace war3_lighting {

namespace {

// --- the light list (War3LightManager) ---

double LightImportance(const PointLight& light, const Vec4& cameraPos) {
  if (!std::isfinite(cameraPos.x) || !std::isfinite(cameraPos.y) || !std::isfinite(cameraPos.z))
    return 0.0;

  const double dx = double(light.position.x) - double(cameraPos.x);
  const double dy = double(light.position.y) - double(cameraPos.y);
  const double dz = double(light.position.z) - double(cameraPos.z);
  const double distSq = dx * dx + dy * dy + dz * dz;
  const double range = std::max(double(light.position.w), 1.0);
  const double intensity = std::max(double(light.color.w), 0.0);
  const double colorPeak = std::max({double(light.color.x), double(light.color.y), double(light.color.z), 0.0});
  // A black light must not take one of the cube slots.
  const double score = intensity * colorPeak * range * range / (1.0 + distSq);
  return std::isfinite(score) && score >= 0.0 ? score : 0.0;
}

// --- the cube plan (war3_point_shadow_cpu_plan.cpp) ---

constexpr float kSqrt2 = 1.41421356237f;
constexpr float kPointShadowFov = 1.5707963f;

struct FaceParameters {
  Vec4 direction;
  Vec4 up;
  Vec4 right;
};

constexpr FaceParameters kFaceParameters[kPointShadowFaces] = {
    {Vec4(1.0f, 0.0f, 0.0f, 0.0f), Vec4(0.0f, -1.0f, 0.0f, 0.0f), Vec4(0.0f, 0.0f, 1.0f, 0.0f)},
    {Vec4(-1.0f, 0.0f, 0.0f, 0.0f), Vec4(0.0f, -1.0f, 0.0f, 0.0f), Vec4(0.0f, 0.0f, -1.0f, 0.0f)},
    {Vec4(0.0f, 1.0f, 0.0f, 0.0f), Vec4(0.0f, 0.0f, 1.0f, 0.0f), Vec4(-1.0f, 0.0f, 0.0f, 0.0f)},
    {Vec4(0.0f, -1.0f, 0.0f, 0.0f), Vec4(0.0f, 0.0f, -1.0f, 0.0f), Vec4(-1.0f, 0.0f, 0.0f, 0.0f)},
    {Vec4(0.0f, 0.0f, 1.0f, 0.0f), Vec4(0.0f, -1.0f, 0.0f, 0.0f), Vec4(-1.0f, 0.0f, 0.0f, 0.0f)},
    {Vec4(0.0f, 0.0f, -1.0f, 0.0f), Vec4(0.0f, -1.0f, 0.0f, 0.0f), Vec4(1.0f, 0.0f, 0.0f, 0.0f)},
};

Vec4 Cross3(const Vec4& lhs, const Vec4& rhs) {
  return {lhs.y * rhs.z - lhs.z * rhs.y, lhs.z * rhs.x - lhs.x * rhs.z, lhs.x * rhs.y - lhs.y * rhs.x, 0.0f};
}

Vec4 Normalize3(Vec4 value) {
  const float lengthSquared = value.x * value.x + value.y * value.y + value.z * value.z;
  if (lengthSquared <= std::numeric_limits<float>::min())
    return value;
  const float inverseLength = 1.0f / std::sqrt(lengthSquared);
  value.x *= inverseLength;
  value.y *= inverseLength;
  value.z *= inverseLength;
  value.w = 0.0f;
  return value;
}

Mat4 Zero() {
  Mat4 m;
  for (auto& row : m.row)
    row = Vec4(0.0f);
  return m;
}

Mat4 MakeLookAtLeftHanded(const Vec4& eye, const Vec4& target, const Vec4& up) {
  const Vec4 forward = Normalize3({target.x - eye.x, target.y - eye.y, target.z - eye.z, 0.0f});
  const Vec4 right = Normalize3(Cross3(up, forward));
  const Vec4 adjustedUp = Cross3(forward, right);

  Mat4 result = Zero();
  result[0][0] = right.x;
  result[0][1] = adjustedUp.x;
  result[0][2] = forward.x;
  result[1][0] = right.y;
  result[1][1] = adjustedUp.y;
  result[1][2] = forward.y;
  result[2][0] = right.z;
  result[2][1] = adjustedUp.z;
  result[2][2] = forward.z;
  result[3][0] = -(eye.x * right.x + eye.y * right.y + eye.z * right.z);
  result[3][1] = -(eye.x * adjustedUp.x + eye.y * adjustedUp.y + eye.z * adjustedUp.z);
  result[3][2] = -(eye.x * forward.x + eye.y * forward.y + eye.z * forward.z);
  result[3][3] = 1.0f;
  return result;
}

// WarVK's MultiplyLikeDxvkMatrix4, written out per component as it is.
Mat4 MultiplyLikeDxvk(const Mat4& lhs, const Mat4& rhs) {
  Mat4 result = Zero();
  for (std::uint32_t vector = 0u; vector < 4u; ++vector) {
    for (std::uint32_t component = 0u; component < 4u; ++component) {
      result[vector][component] = lhs[0][component] * rhs[vector][0] + lhs[1][component] * rhs[vector][1] +
          lhs[2][component] * rhs[vector][2] + lhs[3][component] * rhs[vector][3];
    }
  }
  return result;
}

Mat4 MakePointShadowProjection(float range) {
  const float nearPlane = 1.0f;
  const float farPlane = std::max(range, nearPlane + 1.0f);
  const float tangent = std::tan(kPointShadowFov * 0.5f);
  Mat4 result = Zero();
  result[0][0] = -1.0f / tangent;
  result[1][1] = 1.0f / tangent;
  result[2][2] = farPlane / (farPlane - nearPlane);
  result[2][3] = 1.0f;
  result[3][2] = -(nearPlane * farPlane) / (farPlane - nearPlane);
  return result;
}

bool HasKnownBounds(const Vec4& center, float radius) {
  return radius > 0.0f && std::isfinite(radius) && std::isfinite(center.x) && std::isfinite(center.y) &&
      std::isfinite(center.z);
}

std::uint32_t ResolveCapacity(std::uint32_t resolution, std::uint32_t requestedLights) {
  resolution = std::clamp<std::uint32_t>(resolution, 128u, 2048u);
  requestedLights = std::clamp<std::uint32_t>(requestedLights, 1u, kMaxPointShadowLights);
  const std::uint64_t bytesPerLight = std::uint64_t(resolution) * resolution * 4ull * 6ull;
  const std::uint64_t capacity = std::max<std::uint64_t>(1ull, kPointShadowBudgetBytes / bytesPerLight);
  return std::min<std::uint32_t>(
      requestedLights, static_cast<std::uint32_t>(std::min<std::uint64_t>(capacity, kMaxPointShadowLights)));
}

float FiniteOr(float value, float fallback) {
  return std::isfinite(value) ? value : fallback;
}

} // namespace

PointLightList RankPointLights(const PointLight* lights, std::uint32_t count, const Vec4& cameraPosition) {
  PointLightList list;
  if (!lights || count == 0u)
    return list;

  struct Ranked {
    PointLight light;
    double score = 0.0;
    bool castsShadow = false;
  };
  std::array<Ranked, kMaxPointLights> ranked = {};
  std::uint32_t rankedCount = 0;
  for (std::uint32_t i = 0; i < count; ++i) {
    const PointLight& light = lights[i];
    if (!light.active)
      continue;
    const bool finiteLight = std::isfinite(light.position.x) && std::isfinite(light.position.y) &&
        std::isfinite(light.position.z) && std::isfinite(light.position.w) && std::isfinite(light.color.x) &&
        std::isfinite(light.color.y) && std::isfinite(light.color.z) && std::isfinite(light.color.w);
    const float colorPeak = std::max({light.color.x, light.color.y, light.color.z, 0.0f});
    if (!finiteLight || light.color.w <= 1e-5f || colorPeak <= 0.0f || light.position.w <= 1e-3f)
      continue;
    if (rankedCount >= kMaxPointLights)
      break;
    Ranked item = {};
    item.light = light;
    item.score = LightImportance(light, cameraPosition);
    item.castsShadow = light.shadowIntensity > 1e-4f;
    ranked[rankedCount++] = item;
  }

  // Shadow casters first, then by importance; equal ones keep creation order.
  std::stable_sort(ranked.begin(), ranked.begin() + rankedCount, [](const Ranked& a, const Ranked& b) {
    if (a.castsShadow != b.castsShadow)
      return a.castsShadow && !b.castsShadow;
    return a.score > b.score;
  });

  std::uint32_t shadowPacked = 0;
  std::uint32_t totalPacked = 0;
  std::array<bool, kMaxPointLights> packed = {};
  for (std::uint32_t i = 0; i < rankedCount && shadowPacked < kMaxPointShadowLights; ++i) {
    if (!ranked[i].castsShadow)
      continue;
    list.lights[totalPacked++] = ranked[i].light;
    packed[i] = true;
    ++shadowPacked;
  }
  list.shadowCount = shadowPacked;
  // Every other light, including casters past the first four: they still light.
  for (std::uint32_t i = 0; i < rankedCount && totalPacked < kMaxPointLights; ++i) {
    if (packed[i])
      continue;
    list.lights[totalPacked++] = ranked[i].light;
  }
  list.count = totalPacked;
  list.hasAny = totalPacked > 0u;
  return list;
}

PointLightUniform PackPointLightUniform(const PointLightList& list, const Mat4& view,
                                        const PointShadowSettings& settings) {
  PointLightUniform ubo;
  for (auto& light : ubo.lights)
    light = {};
  if (!PointLightsDrawn(settings, list))
    return ubo;
  ubo.count = std::min<std::uint32_t>(list.count, kMaxPointLights);
  for (std::uint32_t i = 0u; i < ubo.count; ++i) {
    const PointLight& source = list.lights[i];
    ubo.lights[i].position = source.position;
    ubo.lights[i].color = source.color;
    // position.w is the range, not a homogeneous component.
    const Vec4 viewPosition = Transform(view, Vec4(source.position.x, source.position.y, source.position.z, 1.0f));
    ubo.lights[i].params = Vec4(source.shadowIntensity, viewPosition.x, viewPosition.y, viewPosition.z);
  }
  return ubo;
}

PointShadowPlan PlanPointShadows(const PointLightList& list, const PointShadowSettings& settings) {
  PointShadowPlan plan;
  if (!settings.pointLightsEnabled || !settings.pointShadowEnabled || settings.pointShadowMaxLights == 0u ||
      !list.hasAny)
    return plan;
  const std::uint32_t resolution = std::clamp<std::uint32_t>(settings.pointShadowResolution, 128u, 2048u);
  const std::uint32_t requestedLights =
      std::clamp<std::uint32_t>(settings.pointShadowMaxLights, 1u, kMaxPointShadowLights);
  const std::uint32_t capacityLights = ResolveCapacity(resolution, requestedLights);
  const std::uint32_t lightCount = std::min<std::uint32_t>(
      {kMaxPointShadowLights, capacityLights, std::min<std::uint32_t>(list.shadowCount, kMaxPointShadowLights)});
  if (lightCount == 0u)
    return plan;
  for (std::uint32_t i = 0u; i < lightCount; ++i) {
    const PointLight& light = list.lights[i];
    if (!std::isfinite(light.position.x) || !std::isfinite(light.position.y) || !std::isfinite(light.position.z) ||
        !std::isfinite(light.position.w) || !std::isfinite(light.shadowIntensity))
      return plan;
  }

  plan.lightCount = lightCount;
  plan.resolution = resolution;
  plan.capacityLights = capacityLights;
  for (std::uint32_t i = 0u; i < lightCount; ++i) {
    const PointLight& light = list.lights[i];
    PointShadowLightPlan& lightPlan = plan.lights[i];
    lightPlan.lightPositionRange =
        Vec4(light.position.x, light.position.y, light.position.z, std::max(light.position.w, 1.0f));
    lightPlan.shadowIntensity = std::clamp(light.shadowIntensity, 0.0f, 1.0f);

    const Mat4 projection = MakePointShadowProjection(lightPlan.lightPositionRange.w);
    const Vec4 eye(lightPlan.lightPositionRange.x, lightPlan.lightPositionRange.y, lightPlan.lightPositionRange.z,
                   1.0f);
    for (std::uint32_t face = 0u; face < kPointShadowFaces; ++face) {
      const Vec4 target(eye.x + kFaceParameters[face].direction.x, eye.y + kFaceParameters[face].direction.y,
                        eye.z + kFaceParameters[face].direction.z, 1.0f);
      const Mat4 view = MakeLookAtLeftHanded(eye, target, kFaceParameters[face].up);
      lightPlan.faceViewProj[face] = MultiplyLikeDxvk(projection, view);
    }
  }
  return plan;
}

bool PointCasterInRange(const Vec4& center, float radius, const Vec4& lightPositionRange,
                        const PointShadowSettings& settings) {
  if (!HasKnownBounds(center, radius))
    return true;
  const float cullPadding = std::max(1.0f, settings.pointShadowCasterCullPadding);
  const float range = std::max(lightPositionRange.w, 1.0f) * cullPadding;
  const float deltaX = center.x - lightPositionRange.x;
  const float deltaY = center.y - lightPositionRange.y;
  const float deltaZ = center.z - lightPositionRange.z;
  const float reach = range + radius;
  return deltaX * deltaX + deltaY * deltaY + deltaZ * deltaZ <= reach * reach;
}

bool PointCasterOnFace(const Vec4& center, float radius, const Vec4& lightPositionRange, std::uint32_t face,
                       const PointShadowSettings& settings) {
  if (!settings.pointShadowFaceCulling || !HasKnownBounds(center, radius) || face >= kPointShadowFaces)
    return true;
  const FaceParameters& f = kFaceParameters[face];
  const float deltaX = center.x - lightPositionRange.x;
  const float deltaY = center.y - lightPositionRange.y;
  const float deltaZ = center.z - lightPositionRange.z;
  const float viewX = deltaX * f.right.x + deltaY * f.right.y + deltaZ * f.right.z;
  const float viewY = deltaX * f.up.x + deltaY * f.up.y + deltaZ * f.up.z;
  const float viewZ = deltaX * f.direction.x + deltaY * f.direction.y + deltaZ * f.direction.z;
  if (viewZ < -radius)
    return false;
  const float sideMargin = radius * kSqrt2;
  return std::abs(viewX) <= viewZ + sideMargin && std::abs(viewY) <= viewZ + sideMargin;
}

PointShadowUniform PackPointShadowUniform(const PointShadowPlan& plan, const PointShadowSettings& settings,
                                          std::uint32_t readyMask) {
  PointShadowUniform ubo;
  for (auto& light : ubo.lights)
    light = {};
  ubo.lightCount = std::min<std::uint32_t>(plan.lightCount, kMaxPointShadowLights);
  ubo.debugLightIndex = std::min<std::uint32_t>(settings.pointShadowDebugLightIndex, kMaxPointShadowLights - 1u);
  ubo.samplerIndex = 0u;
  const float pcfNear = std::clamp(FiniteOr(settings.pointShadowPcfRadiusNear, 0.65f), 0.0f, 4.0f);
  const float pcfFar = std::clamp(FiniteOr(settings.pointShadowPcfRadiusFar, 1.15f), pcfNear, 6.0f);
  ubo.filterParams = Vec4(pcfNear, pcfFar, std::clamp(FiniteOr(settings.pointShadowTexelBiasScale, 0.50f), 0.0f, 1.0f),
                          std::clamp(FiniteOr(settings.pointShadowRangeFadeStart, 0.78f), 0.50f, 0.98f));
  const float bias = std::max(0.0f, FiniteOr(settings.pointShadowBias, 0.05f));
  for (std::uint32_t i = 0u; i < ubo.lightCount; ++i) {
    const bool ready = (readyMask & (1u << i)) != 0u;
    ubo.lights[i].lightPos = plan.lights[i].lightPositionRange;
    ubo.lights[i].bias = bias;
    ubo.lights[i].enabled = ready ? 1.0f : 0.0f;
    ubo.lights[i].shadowIntensity = ready ? std::clamp(plan.lights[i].shadowIntensity, 0.0f, 1.0f) : 0.0f;
  }
  return ubo;
}

PointCasterPush PackPointCasterPush(const PointShadowPlan& plan, std::uint32_t light, std::uint32_t face,
                                    const CasterDraw& draw, const CasterShadowSettings& settings) {
  PointCasterPush pc;
  const PointShadowLightPlan& lightPlan = plan.lights[std::min<std::uint32_t>(light, kMaxPointShadowLights - 1u)];
  pc.faceViewProj = lightPlan.faceViewProj[std::min<std::uint32_t>(face, kPointShadowFaces - 1u)];
  pc.flags = kCasterFlagPointLinearDepth;
  pc.resolution = plan.resolution;
  pc.lightPositionRange = lightPlan.lightPositionRange;
  if (draw.alphaTested) {
    pc.flags |= kCasterFlagAlphaTest;
    if (settings.alphaShadowHashed)
      pc.flags |= kCasterFlagHashAlpha;
    pc.alphaRef = draw.alphaRef;
  }
  return pc;
}

} // namespace war3_lighting
