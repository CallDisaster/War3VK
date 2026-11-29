// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
#pragma once

// The sun's cascaded shadow maps: WarVK's War3CsmCalculator
// (src/d3d9/d3d9_war3_csm.cpp), moved here without change to the arithmetic.
//
// Differences from the original, none of which changes a result:
// - The caller supplies the inverses of the camera's view and projection
//   (the host computes them with its own matrix library, the editor from its
//   camera), so the core needs no matrix inverse.
// - The world is Z-up: the original's world-up selection always ends there.
// - The host's environment switches (WARVK_CSM_OBLIQUE, _DIST, _MIN_DEG) are
//   config fields; the caller reads its own environment.
// - The development-only RtsReceiverBand fit stays in WarVK.
// - No logging: Compute reports what the original logs in CsmData::events.

#include "wlc_math.h"

#include <array>
#include <cstdint>

namespace war3_lighting {

enum class CsmFitMode : std::uint8_t {
  StableSphere = 0,  // bounding sphere: stable, wastes some resolution
  TightAabb = 1,     // light-space box: sharper, more sensitive to rotation
};

struct CsmConfig {
  std::uint32_t cascadeCount = 4;
  std::uint32_t shadowResolution = 4096;
  float splitLambda = 0.5f;
  float maxDistance = 4000.0f;
  float stableSnap = 1.0f;          // 1 snaps cascade centres to texels
  float depthRangeMargin = 50.0f;
  // A one-sided, toward-sun allowance for casters (full in C2/C3, half in
  // C0/C1).
  float farCasterDepthExtension = 0.0f;
  CsmFitMode fitMode = CsmFitMode::StableSphere;
  // The ground-plane oblique fit (WarVK's default since 2026-11-28): the
  // texel grid stays fixed in world X/Y and the sun enters as a shear onto
  // a plane z0 near the ground, so a moving sun does not make shadow edges
  // flicker. obliqueTargetDistance is how far along the view ray z0 is taken
  // without a ground hint (WARVK_CSM_OBLIQUE_DIST); below obliqueMinDegrees
  // of sun elevation (WARVK_CSM_OBLIQUE_MIN_DEG, 2..45) the sun-aligned fit
  // is used.
  bool oblique = true;
  float obliqueTargetDistance = 1650.0f;
  float obliqueMinDegrees = 2.0f;
};

// The camera of the frame. Matrices are D3D row-vector matrices (wlc_math.h);
// invView and invProj are their inverses. frameSerial increases by one per
// frame; the ground hint ages by it.
struct CsmCamera {
  bool valid = false;
  Mat4 view, proj, invView, invProj;
  std::uint64_t frameSerial = 0;
};

struct CsmCascade {
  Mat4 lightViewProj;   // world -> shadow clip, row-vector
  float splitNear = 0.0f;
  float splitFar = 0.0f;
  Vec4 snappedCenterLightSpace = Vec4(0.0f, 0.0f, 0.0f, 1.0f);
  float texelSize = 0.0f;
};

struct CsmEvents {
  // The oblique plane moved (the original logs "oblique z0=").
  bool obliqueZ0Changed = false;
  bool obliqueZ0FromDepth = false;
  // Cascades whose oblique extent stepped ("oblique extent c=").
  std::uint32_t obliqueExtentChangedMask = 0;
};

struct CsmData {
  std::uint32_t cascadeCount = 0;
  std::array<CsmCascade, 4> cascades = {};
  // The light direction actually used (from the sun toward the ground) and
  // the world's up axis.
  Vec4 lightDirection = Vec4(0.0f, 0.0f, -1.0f, 0.0f);
  Vec4 worldUp = Vec4(0.0f, 0.0f, 1.0f, 0.0f);
  bool oblique = false;
  float obliqueZ0 = 0.0f;
  float obliqueKx = 0.0f, obliqueKy = 0.0f;
  CsmEvents events;
};

class CsmCalculator {
public:
  // lightDirWorld: from the sun toward the ground (the sun cycle's
  // Result::direction). Stateful across frames: keep one calculator per view.
  CsmData Compute(const CsmCamera& camera, const Vec4& lightDirWorld, const CsmConfig& config);

  // The near and far planes of a D3D perspective projection (LH or RH).
  static bool ExtractPerspectiveNearFar(const Mat4& proj, float& outNear, float& outFar);

  // The ground height under the middle of the view, measured some frames
  // ago; the oblique fit uses it while it is at most kGroundHintMaxAge frames
  // older than the camera. A still editor view can give the terrain height
  // at its camera target with the current frame serial.
  void SetGroundHint(float z, std::uint64_t frameSerial);
  static constexpr std::uint64_t kGroundHintMaxAge = 32u;

private:
  bool m_obliqueZ0Valid = false;
  float m_obliqueZ0 = 0.0f;
  std::array<float, 8> m_obliqueExtent = {};
  float m_groundHint = 0.0f;
  std::uint64_t m_groundHintSerial = 0;
  bool m_lightBasisInitialized = false;
  Vec4 m_prevLightRight = Vec4(1.0f, 0.0f, 0.0f, 0.0f);
  Vec4 m_prevLightUp = Vec4(0.0f, 1.0f, 0.0f, 0.0f);
};

} // namespace war3_lighting
