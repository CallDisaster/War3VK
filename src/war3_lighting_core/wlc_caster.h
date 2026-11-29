// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
#pragma once

// The sun's shadow casters: the pipeline state and the per-draw push constants
// WarVK uses (d3d9_war3_shadow.cpp: caster pipeline near "rsState.depthClampEnable",
// the CSM draw loop near "pc.mvp = m_csmData.cascades[c].lightViewProj"), for a
// renderer that draws its own caster geometry with shaders/wlc_shadow_caster*.
//
// The pass, per cascade: a D32_SFLOAT array layer cleared to 1.0; viewport
// x 0, y H, width W, height -H (the D3D-style flip the receiver undoes), depth
// 0..1; depth test and write on, LESS_OR_EQUAL; depth clamp on; no culling;
// the depth bias below. Opaque casters have no fragment shader; alpha-tested
// ones use wlc_shadow_caster.frag.
//
// What casts (WarVK's capture rules): the terrain's main geometry (stage 1,
// cliffs included) and world objects with depth test on. Not: alpha-blended
// layers unless they are also alpha-tested, additive layers, particles,
// ribbons, lightning, the selection overlay, water, the sky and the UI.

#include "wlc_csm.h"

#include <cstdint>

namespace war3_lighting {

// Bits of CasterPush::flags (shaders/wlc_shadow_caster_interface.h).
constexpr std::uint32_t kCasterFlagAlphaTest = 0x4u;
constexpr std::uint32_t kCasterFlagHashAlpha = 0x8u;
constexpr std::uint32_t kCasterFlagTerrain = 0x10u;

// The push constants of shaders/wlc_shadow_caster.glsl (scalar, row_major).
struct CasterPush {
  Mat4 lightViewProj;
  std::uint32_t flags = 0u;
  float alphaRef = 0.0f;
  float terrainDepthBias = 0.0f;
  std::uint32_t reserved = 0u;
};
static_assert(sizeof(CasterPush) == 80u, "matches the GLSL push block");

// The fields of War3ShadowSettings the caster pass reads, with their defaults.
struct CasterShadowSettings {
  float casterDepthBias = 1.0f;
  float casterSlopeBias = 1.5f;
  // About four texels. Triangles nearly parallel to the light would otherwise
  // be pushed far behind themselves and lose their contact with the ground.
  float casterBiasClamp = 0.001f;
  float alphaShadowFarAlphaRefBias = 0.0f;
  bool alphaShadowHashed = false;
};

// The caster pipeline's rasterizer depth bias. The clamp is authored for a
// 4096 map, like the receiver bias, so its size in texels does not shrink with
// a smaller map.
struct CasterDepthBias {
  bool enabled = false;
  float constant = 0.0f;
  float slope = 0.0f;
  float clamp = 0.0f;
};
CasterDepthBias CasterPipelineDepthBias(const CasterShadowSettings& settings, std::uint32_t shadowResolution);

// The terrain moves away from the light by about three texels (NDC depth), so
// what stands on the ground keeps its contact shadow.
float TerrainCasterDepthBias(std::uint32_t shadowResolution);

// The far-cascade raise of the alpha reference (war3_shadow_alpha_cascade_contract.h).
float CasterAlphaRefBias(float farAlphaRefBias, std::uint32_t cascadeIndex, std::uint32_t cascadeCount);

struct CasterDraw {
  bool terrain = false;      // the terrain's main geometry (WarVK stage 1), cliffs included
  bool alphaTested = false;  // alpha test on and a diffuse texture bound
  float alphaRef = 0.0f;     // the draw's alpha reference, 0..1 (D3DRS_ALPHAREF / 255)
};

// One draw's push constants in one cascade.
CasterPush PackCasterPush(const CsmData& csm, std::uint32_t cascadeIndex, std::uint32_t shadowResolution,
                          const CasterDraw& draw, const CasterShadowSettings& settings = {});

} // namespace war3_lighting
