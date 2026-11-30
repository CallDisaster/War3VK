// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
#pragma once

// Point lights and their cube shadows, as WarVK draws them:
// - the per-frame light list: d3d9_war3_light.h, War3LightManager::BuildSnapshotLocked;
// - the receiver's light block: d3d9_war3_shadow.cpp, "freezePointUniform";
// - the cube plan (which lights get a cube, face matrices, caster culling):
//   war3/render/war3_point_shadow_cpu_plan.cpp;
// - the receiver's point-shadow block: d3d9_war3_shadow.cpp, "PointShadowUniform pointShadowUbo";
// - the cube caster draw: d3d9_war3_shadow.cpp, "kShadowCasterFlagPointShadowLinearDepth".
//
// The cube pass, per shadow light and face: a D32_SFLOAT cube-array layer
// (6 * light + face) cleared to 1.0; viewport x 0, y 0, width R, height R (not
// flipped, unlike the CSM layers), depth 0..1; depth test and write on,
// LESS_OR_EQUAL; depth clamp on; no culling. Every caster, opaque or not, uses
// shaders/wlc_shadow_caster_point.frag: it writes the radial distance / range
// as the depth, so the rasterizer's depth bias does nothing here. The casters
// are the sun's casters (wlc_caster.h), with the same alpha rule but no
// far-cascade raise of the alpha reference.

#include "wlc_caster.h"
#include "wlc_math.h"

#include <array>
#include <cstdint>

namespace war3_lighting {

constexpr std::uint32_t kMaxPointLights = 16u;
constexpr std::uint32_t kMaxPointShadowLights = 4u;
constexpr std::uint32_t kPointShadowFaces = 6u;
// Cube memory WarVK allows: 2048 faces fit one light, 1024 faces four.
constexpr std::uint64_t kPointShadowBudgetBytes = 96ull * 1024ull * 1024ull;

constexpr std::uint32_t kCasterFlagPointLinearDepth = 0x20u;

// One authored light (pointLight.* commands), as WarVK stores it.
struct PointLight {
  Vec4 position;                // xyz = world position, w = range (WarVK stores max(1, range))
  Vec4 color;                   // rgb = colour (>= 0), w = intensity (>= 0)
  float shadowIntensity = 0.0f; // 0..1; pointLight.setShadowEnabled sets 1 or 0
  bool active = true;           // pointLight.setEnabled
};

// The frame's lights: shadow casters first (at most four), then the rest by
// importance. Index i of the cube plan is index i here.
struct PointLightList {
  std::array<PointLight, kMaxPointLights> lights = {};
  std::uint32_t count = 0;
  std::uint32_t shadowCount = 0;
  bool hasAny = false;
};

// lights: every live light in creation order (at most 16; WarVK refuses a 17th
// create). cameraPosition: the eye in world space (WarVK: inverse(view)[3]).
// Inactive, non-finite, black, zero-intensity and zero-range lights drop out.
PointLightList RankPointLights(const PointLight* lights, std::uint32_t count, const Vec4& cameraPosition);

// The point-light fields of War3ShadowSettings, with their defaults. In a map,
// a successful pointLight.create turns pointLightsEnabled on;
// pointLight.setShadowEnabled(id, true) turns both switches on;
// pointLight.setShadowConfig(id, resolution, bias) sets the resolution and bias
// and turns both on. Nothing turns them off again.
struct PointShadowSettings {
  bool pointLightsEnabled = false;
  bool pointShadowEnabled = false;
  std::uint32_t pointShadowMaxLights = 1;
  std::uint32_t pointShadowResolution = 1024;
  float pointShadowBias = 0.05f;
  float pointShadowPcfRadiusNear = 0.65f;
  float pointShadowPcfRadiusFar = 1.15f;
  float pointShadowTexelBiasScale = 0.50f;
  float pointShadowRangeFadeStart = 0.78f;
  float pointShadowCasterCullPadding = 1.20f;
  bool pointShadowFaceCulling = true;
  std::uint32_t pointShadowDebugLightIndex = 0;
};

// Whether the receiver draws point lights at all (ReceiverFrame::pointLights).
inline bool PointLightsDrawn(const PointShadowSettings& settings, const PointLightList& list) {
  return settings.pointLightsEnabled && list.hasAny;
}

// The receiver's light block (shaders/wlc_receiver.frag, LightBlock), 784 bytes.
struct PointLightUniform {
  std::uint32_t count = 0;
  std::uint32_t pad[3] = {0u, 0u, 0u};
  struct Light {
    Vec4 position; // xyz, w = range
    Vec4 color;    // rgb, w = intensity
    Vec4 params;   // x = shadow intensity, yzw = position in view space
  } lights[kMaxPointLights];
};
static_assert(sizeof(PointLightUniform) == 784u, "matches the receiver's LightBlock");

// view: the camera's world-to-view matrix, the same one as ReceiverFrame::view.
// All zero unless PointLightsDrawn.
PointLightUniform PackPointLightUniform(const PointLightList& list, const Mat4& view,
                                        const PointShadowSettings& settings);

struct PointShadowLightPlan {
  Vec4 lightPositionRange;     // xyz, w = max(range, 1)
  float shadowIntensity = 0.0f;
  Mat4 faceViewProj[kPointShadowFaces]; // row-vector matrices, like CsmCascade::lightViewProj
};

// Which lights get a cube this frame. lightCount 0: no cube pass, and the
// receiver's point-shadow block says so.
struct PointShadowPlan {
  std::uint32_t lightCount = 0;
  std::uint32_t resolution = 0;     // face size, 128..2048
  std::uint32_t capacityLights = 0; // cubes to allocate (the array has 6 * capacityLights layers)
  std::array<PointShadowLightPlan, kMaxPointShadowLights> lights = {};
};

PointShadowPlan PlanPointShadows(const PointLightList& list, const PointShadowSettings& settings);

// Caster culling for one cube (bounding sphere in world space; radius <= 0 or
// non-finite means unknown, which always draws). Both tests only ever keep
// more than the face can see, so culling never changes the image.
bool PointCasterInRange(const Vec4& center, float radius, const Vec4& lightPositionRange,
                        const PointShadowSettings& settings);
bool PointCasterOnFace(const Vec4& center, float radius, const Vec4& lightPositionRange, std::uint32_t face,
                       const PointShadowSettings& settings);

// The receiver's point-shadow block (shaders/wlc_receiver.frag, PointShadowBlock), 160 bytes.
struct PointShadowUniform {
  std::uint32_t lightCount = 0;
  std::uint32_t debugLightIndex = 0;
  std::uint32_t samplerIndex = 0; // WarVK: DXVK's sampler index; unused by the core's shader
  std::uint32_t pad2 = 0;
  Vec4 filterParams; // x = PCF radius near, y = far, z = texel bias scale, w = range fade start
  struct Light {
    Vec4 lightPos; // xyz, w = range
    float bias = 0.0f;
    float enabled = 0.0f;
    float shadowIntensity = 0.0f;
    float pad0 = 0.0f;
  } lights[kMaxPointShadowLights];
};
static_assert(sizeof(PointShadowUniform) == 160u, "matches the receiver's PointShadowBlock");

// readyMask bit i: light i's six faces were drawn this frame (all of them by
// default). A light whose cube is missing reads as unshadowed.
PointShadowUniform PackPointShadowUniform(const PointShadowPlan& plan, const PointShadowSettings& settings,
                                          std::uint32_t readyMask = 0xfu);

// The push constants of shaders/wlc_shadow_caster_point.frag. The first 80
// bytes are CasterPush's, so the sun casters' vertex shader serves the cube
// pass unchanged.
struct PointCasterPush {
  Mat4 faceViewProj;
  std::uint32_t flags = 0u;
  float alphaRef = 0.0f;
  float terrainDepthBias = 0.0f; // always 0: the fragment shader writes the depth
  std::uint32_t resolution = 0u;
  Vec4 lightPositionRange;
};
static_assert(sizeof(PointCasterPush) == 96u, "matches the GLSL push block");

PointCasterPush PackPointCasterPush(const PointShadowPlan& plan, std::uint32_t light, std::uint32_t face,
                                    const CasterDraw& draw, const CasterShadowSettings& settings = {});

} // namespace war3_lighting
