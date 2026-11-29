// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
//
// Moved from War3ShadowReceiverPass::Run (d3d9_war3_shadow.cpp) without
// change to the values; the pass's own state became ReceiverFrame fields.

#include "wlc_receiver.h"

#include <algorithm>
#include <cmath>

namespace war3_lighting {

WorldPcss WorldPcss::Validated(float angleDeg, float search, float minRadius, float maxRadius) {
  WorldPcss v{angleDeg, search, minRadius, maxRadius};
  if (!std::isfinite(v.angleDeg) || v.angleDeg < 0.0f) v.angleDeg = 0.0f;
  v.angleDeg = std::min(v.angleDeg, 4.0f);
  v.search = std::isfinite(v.search) ? std::clamp(v.search, 0.5f, 128.0f) : 12.0f;
  v.minRadius = std::isfinite(v.minRadius) ? std::clamp(v.minRadius, 0.0f, 16.0f) : 0.75f;
  v.maxRadius = std::isfinite(v.maxRadius) ? std::clamp(v.maxRadius, std::max(v.minRadius, 0.5f), 128.0f) : 16.0f;
  return v;
}

ReceiverUniform PackReceiverUniform(const ReceiverFrame& frame, const ReceiverShadowSettings& shadows,
                                    const WorldPcss& worldPcss) {
  static const CsmData kNoCascades{};
  const CsmData& csm = frame.csm ? *frame.csm : kNoCascades;

  ReceiverUniform ubo = {};
  ubo.view = frame.view;
  ubo.invViewProj = frame.invViewProj;
  const std::uint32_t lastCascadeIndex = csm.cascadeCount > 0u ? csm.cascadeCount - 1u : 0u;
  for (std::uint32_t i = 0; i < 4; i++)
    ubo.lightViewProj[i] = (i < csm.cascadeCount) ? csm.cascades[i].lightViewProj
                                                  : csm.cascades[lastCascadeIndex].lightViewProj;
  const float split0 = csm.cascades[0].splitFar;
  const float split1 = (csm.cascadeCount > 1) ? csm.cascades[1].splitFar : split0;
  const float split2 = (csm.cascadeCount > 2) ? csm.cascades[2].splitFar : split1;
  const float split3 = (csm.cascadeCount > 3) ? csm.cascades[3].splitFar : split2;
  ubo.splitFar = Vec4(split0, split1, split2, split3);

  float pcfRadius = shadows.pcfRadius;
  if (frame.semanticStability && frame.pcfRadiusOverride >= 0.0f)
    pcfRadius = frame.pcfRadiusOverride;
  const float invShadowRes = 1.0f / float(std::max<std::uint32_t>(frame.shadowResolution, 1u));
  ubo.params = Vec4(frame.shadowStrength, pcfRadius, invShadowRes, float(csm.cascadeCount));

  const float biasResolutionScale = 4096.0f * invShadowRes;
  const float receiverBias = shadows.receiverBias * biasResolutionScale;
  const float pointLightsEnabled = frame.pointLights ? 1.0f : 0.0f;
  ubo.params2 = Vec4(receiverBias, shadows.cascadeBlendRange, float(int(shadows.debugMode)), pointLightsEnabled);

  const float invViewportW = 1.0f / std::max(frame.viewportWidth, 1.0f);
  const float invViewportH = 1.0f / std::max(frame.viewportHeight, 1.0f);
  const float pcssEnable = (!frame.semanticStability && shadows.pcssEnabled) ? 1.0f : 0.0f;
  const float pcssSearchRadius = std::max(shadows.pcssSearchRadius, 0.0f);
  ubo.params3 = Vec4(invViewportW, invViewportH, pcssEnable, pcssSearchRadius);
  const float pcssMinRadius = std::max(shadows.pcssMinRadius, 0.0f);
  const float pcssMaxRadius = std::max(shadows.pcssMaxRadius, pcssMinRadius);
  const float pcssDepthScale = std::max(shadows.pcssDepthScale, 0.0f);
  const float cascadeBiasScale = std::clamp(shadows.cascadeBiasScale, 0.0f, 1.0f);
  ubo.params4 = Vec4(pcssMinRadius, pcssMaxRadius, pcssDepthScale, cascadeBiasScale);

  Vec4 sunDir = frame.sunDirection;
  const float sunLen2 = sunDir.x * sunDir.x + sunDir.y * sunDir.y + sunDir.z * sunDir.z;
  if (sunLen2 > 1e-6f) {
    const float invLen = 1.0f / std::sqrt(sunLen2);
    sunDir.x *= invLen;
    sunDir.y *= invLen;
    sunDir.z *= invLen;
  }
  ubo.sunDir = sunDir;

  const float normalBiasScale = frame.semanticStability
      ? 0.0f : std::max(shadows.normalBiasScale, 0.0f) * biasResolutionScale;
  const float receiverMode = frame.semanticStability ? 0.0f : float(shadows.receiverMode);
  const float rimIntensity = frame.semanticStability ? 0.0f : std::max(shadows.rimIntensity, 0.0f);
  const float rimPower = std::max(shadows.rimPower, 0.1f);
  ubo.params5 = Vec4(normalBiasScale, rimIntensity, rimPower, receiverMode);
  const float pcfRotateMode = (!frame.semanticStability && shadows.pcfRotate) ? float(shadows.pcfRotateMode) : 0.0f;
  const float pcfCascadeRadiusScale = std::clamp(shadows.pcfCascadeRadiusScale, 0.0f, 1.0f);
  ubo.params6 = Vec4(float(shadows.pcfKernel), pcfRotateMode, float(shadows.pcssSearchKernel), pcfCascadeRadiusScale);
  if (pcssEnable > 0.5f && worldPcss.angleDeg > 0.0f) {
    ubo.params3.w = worldPcss.search;
    ubo.params4.x = worldPcss.minRadius;
    ubo.params4.y = worldPcss.maxRadius;
    ubo.params4.z = -std::tan(worldPcss.angleDeg * 0.0174532925f);
    ubo.params6.w = 0.0f;
  }

  ubo.viewport = Vec4(frame.viewportX, frame.viewportY, frame.viewportWidth, frame.viewportHeight);
  ubo.viewportZ = Vec4(frame.viewportMinZ, frame.viewportMaxZ, frame.terrainCasterMask ? 1.0f : 0.0f,
                       kTerrainCasterMaskDepthEpsilon);
  ubo.depthContract = Vec4(frame.farClearRaw, frame.farClearKnown ? 1.0f : 0.0f, frame.rawDepthQuantum, 0.0f);
  {
    const auto finiteOr = [](float v, float d) { return std::isfinite(v) ? v : d; };
    const float fadeStart = std::clamp(finiteOr(frame.water.shadowFadeStart, 24.0f), 0.0f, 512.0f);
    const float fadeEnd = std::clamp(finiteOr(frame.water.shadowFadeEnd, 72.0f), fadeStart + 1.0f, 1024.0f);
    ubo.water = Vec4(fadeStart, fadeEnd, std::clamp(finiteOr(frame.water.surfaceShadow, 0.3f), 0.0f, 1.0f),
                     frame.water.frameValid ? 1.0f : 0.0f);
  }
  {
    const auto share = [](float v) { return std::isfinite(v) ? std::clamp(v, 0.0f, 4.0f) : 1.0f; };
    ubo.shadowTint = Vec4(share(frame.shadowTint.x), share(frame.shadowTint.y), share(frame.shadowTint.z), 0.0f);
  }

  ubo.prevViewProj = frame.hasPrevViewProj ? frame.prevViewProj : frame.viewProj;
  const float taaBlend = std::clamp(shadows.shadowTaaBlendFactor, 0.0f, 1.0f);
  const float taaClamp = shadows.shadowTaaNeighborClamp ? 1.0f : 0.0f;
  ubo.taaParams = Vec4(float(frame.taaMode), taaBlend, taaClamp, frame.taaMode == 3u ? 1.0f : 0.0f);
  ubo.proj = frame.proj;

  const std::uint32_t requestedLights = std::clamp<std::uint32_t>(shadows.pointRayShadowMaxLights, 1u, 2u);
  const std::uint32_t maxLights = std::min<std::uint32_t>(requestedLights, frame.pointRayEligibleLights);
  const float strength = std::clamp(shadows.pointRayShadowStrength, 0.0f, 1.0f);
  const bool active = pointLightsEnabled > 0.5f && shadows.pointRayShadowEnabled && maxLights > 0u &&
                      strength > 1.0e-4f;
  const float maxDistance = std::clamp(shadows.pointRayShadowMaxDistance, 32.0f, 2400.0f);
  const float thickness = std::clamp(shadows.pointRayShadowThickness, 1.0f, 160.0f);
  const std::uint32_t steps = std::clamp<std::uint32_t>(shadows.pointRayShadowSteps, 4u, 32u);
  const float startOffset = std::clamp(shadows.pointRayShadowStartOffset, 1.0f, 96.0f);
  const bool hiZ = frame.pointRayHiZActive && frame.pointRayHiZLightCount == maxLights;
  ubo.pointRayParams = Vec4(active ? (hiZ ? 2.0f : 1.0f) : 0.0f, strength, maxDistance, thickness);
  ubo.pointRayParams2 = Vec4(float(steps), startOffset, float(maxLights),
                             hiZ ? float(frame.pointRayHiZLightCount) : 0.0f);
  return ubo;
}

} // namespace war3_lighting
