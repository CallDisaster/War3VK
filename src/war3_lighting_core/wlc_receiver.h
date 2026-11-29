// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
#pragma once

// The uniform block of the sun's shadow receiver
// (subprojects/war3fx/shaders/war3_shadow_receiver.frag, set 1 binding 3,
// scalar, row_major) and how WarVK fills it. The receiver is a full-screen
// pass after the world: it rebuilds the world position from depth and darkens
// the colour where the cascades shadow it.
//
// The packing is the one in War3ShadowReceiverPass::Run
// (d3d9_war3_shadow.cpp, "ShadowReceiverUniform ubo"), with the pass's
// decisions (strength, TAA mode, point lights, water) taken as inputs.
// The host still packs with its own code; when it switches to this function,
// its captures must not change.

#include "wlc_csm.h"
#include "wlc_math.h"

#include <cstddef>
#include <cstdint>

namespace war3_lighting {

struct ReceiverUniform {
  Mat4 view;
  Mat4 invViewProj;
  Mat4 lightViewProj[4];
  Vec4 splitFar;
  Vec4 params;     // shadowStrength, pcfRadius, 1/shadowRes, cascadeCount
  Vec4 params2;    // receiverBias, cascadeBlendRange, debugMode, pointLights
  Vec4 params3;    // 1/viewportW, 1/viewportH, pcssEnable, pcssSearchRadius
  Vec4 params4;    // pcssMin, pcssMax, pcssDepthScale (negative: -tan of the light radius), cascadeBiasScale
  Vec4 sunDir;     // from the sun toward the ground, normalized
  Vec4 params5;    // normalBiasScale, rimIntensity, rimPower, receiverMode
  Vec4 params6;    // pcfKernel, pcfRotateMode, pcssSearchKernel, pcfCascadeRadiusScale
  Vec4 viewport;   // x, y, width, height (D3D9 viewport)
  Vec4 viewportZ;  // minZ, maxZ, terrain caster mask on, its depth epsilon
  Mat4 prevViewProj;
  Vec4 taaParams;  // mode, blend, neighbour clamp, has history
  Mat4 proj;
  Vec4 pointRayParams;
  Vec4 pointRayParams2;
  Vec4 depthContract;  // far clear raw value, known, raw depth quantum, 0
  Vec4 water;          // shadow fade start, end, surface shadow, water frame valid
  Vec4 shadowTint;
};
static_assert(sizeof(ReceiverUniform) == 768u, "matches the GLSL scalar layout");
static_assert(offsetof(ReceiverUniform, sunDir) == 464u, "receiver ABI");
static_assert(offsetof(ReceiverUniform, prevViewProj) == 544u, "receiver ABI");
static_assert(offsetof(ReceiverUniform, proj) == 624u, "receiver ABI");
static_assert(offsetof(ReceiverUniform, pointRayParams) == 688u, "receiver ABI");
static_assert(offsetof(ReceiverUniform, depthContract) == 720u, "receiver ABI");

// The fields of War3ShadowSettings the receiver reads, with their defaults.
struct ReceiverShadowSettings {
  float pcfRadius = 0.70f;
  float receiverBias = 0.0004f;
  float cascadeBlendRange = 120.0f;
  std::uint32_t debugMode = 0;          // War3ShadowDebugMode
  bool pcssEnabled = true;
  float pcssSearchRadius = 6.0f;
  float pcssMinRadius = 1.0f;
  float pcssMaxRadius = 3.0f;
  float pcssDepthScale = 30.0f;
  float cascadeBiasScale = 0.0f;
  float normalBiasScale = 0.0005f;
  float rimIntensity = 0.0f;
  float rimPower = 2.0f;
  std::uint32_t receiverMode = 1;       // War3ShadowReceiverMode::NormalBias
  std::uint32_t pcfKernel = 2;          // War3ShadowPcfKernel::Poisson16
  bool pcfRotate = false;
  std::uint32_t pcfRotateMode = 0;      // War3ShadowPcfRotateMode::Off
  std::uint32_t pcssSearchKernel = 0;   // War3ShadowPcssSearchKernel::Grid3x3
  float pcfCascadeRadiusScale = 0.5f;
  float shadowTaaBlendFactor = 0.20f;
  bool shadowTaaNeighborClamp = true;
  bool pointRayShadowEnabled = false;
  std::uint32_t pointRayShadowMaxLights = 1;
  std::uint32_t pointRayShadowSteps = 12;
  float pointRayShadowMaxDistance = 480.0f;
  float pointRayShadowThickness = 24.0f;
  float pointRayShadowStartOffset = 10.0f;
  float pointRayShadowStrength = 0.85f;
};

// The world-scale penumbra (WarVK default since 2026-11-28): a light of
// angleDeg radius; search, minimum and maximum radius in world units. The
// host reads WARVK_PCSS_LIGHT_ANGLE / WARVK_PCSS_WORLD into it; angle 0 keeps
// the older texel model.
struct WorldPcss {
  float angleDeg = 1.0f;
  float search = 12.0f;
  float minRadius = 0.75f;
  float maxRadius = 16.0f;
  // The host's validation of raw values.
  static WorldPcss Validated(float angleDeg, float search, float minRadius, float maxRadius);
};

struct ReceiverWater {
  float shadowFadeStart = 24.0f;
  float shadowFadeEnd = 72.0f;
  float surfaceShadow = 0.3f;
  bool frameValid = false;  // the water pass has this frame's water
};

// One frame's inputs. Matrices are D3D row-vector matrices of the main world
// camera (viewProj = view x proj, invViewProj its inverse).
struct ReceiverFrame {
  Mat4 view, proj, viewProj, invViewProj;
  // The D3D9 viewport of the world.
  float viewportX = 0.0f, viewportY = 0.0f, viewportWidth = 1.0f, viewportHeight = 1.0f;
  float viewportMinZ = 0.0f, viewportMaxZ = 1.0f;
  const CsmData* csm = nullptr;
  std::uint32_t shadowResolution = 4096;
  // The sun's shadow strength (the sun cycle's), 0 when no usable shadow map
  // was drawn this frame; its tint (the sun cycle's shadowTint).
  float shadowStrength = 0.0f;
  Vec4 shadowTint = Vec4(1.0f, 1.0f, 1.0f, 0.0f);
  // The light direction: the CSM's while it has cascades, else the sun's.
  Vec4 sunDirection = Vec4(0.0f, 0.0f, -1.0f, 0.0f);
  // A pcf radius forced by the host's semantic stability mode, < 0 for none.
  bool semanticStability = false;
  float pcfRadiusOverride = -1.0f;
  bool pointLights = false;
  bool terrainCasterMask = false;
  // The depth buffer: the raw value the world's depth is cleared to, and one
  // step of the depth format (1/65535 for D16, 1/16777215 for D24, 2^-23 for
  // D32F).
  float farClearRaw = 1.0f;
  bool farClearKnown = true;
  float rawDepthQuantum = 1.0f / 8388608.0f;
  // 0 off, 1 visibility prepass, 2 temporal without history, 3 with history.
  // prevViewProj: the history's view-projection while it is readable, else
  // the last frame's; without either (hasPrevViewProj false) this frame's.
  std::uint32_t taaMode = 0;
  bool hasPrevViewProj = false;
  Mat4 prevViewProj;
  // Point lights eligible for screen-space ray shadows, and the Hi-Z result.
  std::uint32_t pointRayEligibleLights = 0;
  bool pointRayHiZActive = false;
  std::uint32_t pointRayHiZLightCount = 0;
  ReceiverWater water;
};

ReceiverUniform PackReceiverUniform(const ReceiverFrame& frame, const ReceiverShadowSettings& shadows,
                                    const WorldPcss& worldPcss);

// The terrain caster mask's depth epsilon (war3_internal_test_config.h).
constexpr float kTerrainCasterMaskDepthEpsilon = 0.0005f;

} // namespace war3_lighting
