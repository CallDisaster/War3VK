#version 460
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
//
// 太阳阴影加点光的接收端，全屏一遍：wlc_sun_receiver.frag 再加 WarVK war3_shadow_receiver.frag 的点光。
// 每盏灯按距离窗口、兰伯特与立方阴影，把“游戏画好的颜色 × 灯色”加到太阳的结果上。
// 地图没有点光时用 wlc_sun_receiver.frag 即可，两者的太阳结果相同。
// main 以外的函数在 wlc_csm_receiver_body.glsl 和 wlc_point_receiver_body.glsl，main 的点光结尾在
// wlc_point_receiver_tail.glsl，都由 tests/port_shaders.py 从 WarVK 原文生成。main 其余部分与
// wlc_sun_receiver.frag 相同，只按原文改回两处点光条件（strength 为 0 时还要没有灯才提前返回；
// pointLightsEnabled 取自 UBO 和灯数）。没有移植的：原生模型光、屏幕空间接触光线、调试模式 6。

#extension GL_EXT_scalar_block_layout : require
#extension GL_GOOGLE_include_directive : enable

// set 0 的绑定表（见 README“2b 绑定表”）。
// 768 字节，由 wlc::PackReceiverUniform 填写；字段与 WarVK 的 ShadowData 逐个相同。
layout(set = 0, binding = 0, scalar, row_major)
uniform ShadowData {
  mat4 u_view;
  mat4 u_invViewProj;
  mat4 u_lightViewProj[4];
  vec4 u_splitFar;  // view-space z
  vec4 u_params;    // x=shadowStrength, y=pcfRadius, z=invShadowRes, w=cascadeCount
  vec4 u_params2;   // x=receiverBias, y=cascadeBlendRange, z=debugMode, w=pointLightsEnabled
  vec4 u_params3;   // x=视口宽倒数, y=视口高倒数, z=pcssEnable, w=pcssSearchRadius(texel)
  vec4 u_params4;   // x=pcssMinRadius(texel), y=pcssMaxRadius(texel), z=pcssDepthScale, w=cascadeBiasScale
  vec4 u_sunDir;    // xyz=direction, w=unused
  vec4 u_params5;   // x=normalBiasScale, y=rimIntensity, z=rimPower, w=receiverMode
  vec4 u_params6;   // x=pcfKernel, y=pcfRotateMode, z=pcssSearchKernel, w=pcfCascadeRadiusScale
  vec4 u_viewport;  // x=vpX, y=vpY, z=vpW, w=vpH
  vec4 u_viewportZ; // x=minZ, y=maxZ, z=S1 terrain mask enabled, w=mask epsilon
  mat4 u_prevViewProj;
  vec4 u_taaParams;
  mat4 u_proj;
  vec4 u_pointRayParams;
  vec4 u_pointRayParams2;
  // x=projection-derived far clear raw, y=known, z=raw depth quantum
  vec4 u_depthContract;
  vec4 u_water;
  // rgb = each channel's share of the sun shadow's strength (1 1 1: a grey
  // shadow). The shadow takes the beam and leaves the sky's light.
  vec4 u_shadowTint;
} ubo;
// 场景颜色与原始深度，按像素取（texelFetch），采样器随意。
layout(set = 0, binding = 1) uniform sampler2D u_color;
layout(set = 0, binding = 2) uniform sampler2D u_depth;
// 级联阴影图（D32F 数组，每级一层）：同一张图绑两次。
// 3：NEAREST、CLAMP_TO_EDGE、不比较；4：比较 LESS_OR_EQUAL，比较方式 0/2 用 NEAREST，1 用 LINEAR。
layout(set = 0, binding = 3) uniform sampler2DArray u_shadowRaw;
layout(set = 0, binding = 4) uniform sampler2DArrayShadow u_shadowCompare;
// 地表投射物遮罩（R8 数组，每级一层），只在 ubo.u_viewportZ.z > 0.5 时读；不用时绑任一 2D 数组图。
layout(set = 0, binding = 5) uniform sampler2DArray u_casterMask;

struct PointLight {
    vec4 pos;   // xyz, w=range
    vec4 color; // rgb, w=intensity
    // x=authored shadow intensity; yzw=per-frame view-space position
    vec4 params;
};

// 784 字节，由 wlc::PackPointLightUniform 填写；u_pad 恒为 0（非 0 是 WarVK 的原生模型光）。
layout(set = 0, binding = 6, scalar)
uniform LightBlock {
    uint u_count;
    uint u_pad[3];  // Align to 16 bytes (match C++ side)
    PointLight u_lights[16];
} lights;

const uint POINT_SHADOW_MAX_LIGHTS = 4u;

struct PointShadowLightData {
    vec4 lightPos;  // xyz=position, w=range
    float bias;
    float enabled;
    float shadowIntensity;
    float pad0;
};

// 点光立方阴影：D32F 立方体数组，第 i 盏投影灯占第 i 个立方体（第 6i..6i+5 层）。
// NEAREST、CLAMP_TO_EDGE、不比较，PCF 在着色器里做。没有点光阴影时绑任一立方体数组。
layout(set = 0, binding = 7) uniform samplerCubeArray u_pointShadow;

// 160 字节，由 wlc::PackPointShadowUniform 填写；u_samplerIndex 不用。
layout(set = 0, binding = 8, scalar)
uniform PointShadowBlock {
    uint u_lightCount;
    uint u_debugLightIndex;
    uint u_samplerIndex;
    uint u_pad2;
    // x=pcfNear y=pcfFar z=texelBiasScale w=rangeFadeStart
    vec4 u_filterParams;
    PointShadowLightData u_lights[POINT_SHADOW_MAX_LIGHTS];
} pointShadow;

layout(push_constant, scalar)
uniform push_block {
  // 0=nearest comparison, 1=hardware comparison-linear,
  // 2=manual compare-first 2x2 fallback.
  uint p_shadowCompareMode;
};

// 像素中心：WarVK 经 DXVK 画 D3D9，视口已偏半像素，像素中心落在整数坐标上，取 0；原生 Vulkan 取 0.5。
layout(constant_id = 0) const float WLC_PIXEL_CENTER = 0.0;
// 颜色/深度图第 0 行对应 NDC y = +1（D3D 的方向，WarVK 如此）取 true；第 0 行是 NDC y = −1 取 false。
layout(constant_id = 1) const bool WLC_ROW0_IS_NDC_TOP = true;

layout(location = 0) out vec4 o_color;

#include "wlc_csm_receiver_body.glsl"
#include "wlc_point_receiver_body.glsl"

void main() {
  ivec2 pix = ivec2(gl_FragCoord.xy);

  vec4 col = texelFetch(u_color, pix, 0);

  // Depth is required for world position reconstruction
  float depth = texelFetch(u_depth, pix, 0).r;

  // Derivatives are undefined in non-uniform control flow. Build finite,
  // branchless-safe reconstruction candidates before *any* per-pixel return,
  // then keep the original fail-soft decisions below. Invalid data contributes
  // a zero derivative candidate; it never reaches a texture coordinate, array
  // index, or float-to-int conversion.
  vec2 rawVpMin = ubo.u_viewport.xy;
  vec2 rawVpSize = ubo.u_viewport.zw;
  bool viewportValid = validVec2(rawVpMin) && validVec2(rawVpSize);
  vec2 vpMin = viewportValid ? rawVpMin : vec2(0.0);
  vec2 vpSize = max(viewportValid ? rawVpSize : vec2(1.0), vec2(1.0));
  bool depthValid = validFloat(depth);
  float safeDepth = depthValid ? depth : 0.0;
  float minZ = ubo.u_viewportZ.x;
  float maxZ = ubo.u_viewportZ.y;
  bool depthRangeValid = validFloat(minZ) && validFloat(maxZ);
  float safeMinZ = validFloat(minZ) ? minZ : 0.0;
  float safeMaxZ = validFloat(maxZ) ? maxZ : 1.0;
  float depthSpan = safeMaxZ - safeMinZ;
  bool normalizedDepth = depthRangeValid && abs(depthSpan) > 1e-6;
  float safeDepthSpan = normalizedDepth ? depthSpan : 1.0;
  float depthNCandidate = normalizedDepth
      ? (safeDepth - safeMinZ) / safeDepthSpan
      : safeDepth;
  depthNCandidate = clamp(depthNCandidate, 0.0, 1.0);
  vec2 uvVpCandidate = (vec2(pix) + vec2(WLC_PIXEL_CENTER) - vpMin) / vpSize;
  vec4 clipCandidate = vec4(
      uvVpCandidate.x * 2.0 - 1.0,
      WLC_ROW0_IS_NDC_TOP ? 1.0 - uvVpCandidate.y * 2.0
                          : uvVpCandidate.y * 2.0 - 1.0,
      depthNCandidate, 1.0);
  vec4 worldHCandidate = clipCandidate * ubo.u_invViewProj;
  bool worldHCandidateValid = validVec4(worldHCandidate) &&
      abs(worldHCandidate.w) >= 1e-6;
  float safeWorldW = worldHCandidateValid ? worldHCandidate.w : 1.0;
  vec3 worldPosCandidate = worldHCandidateValid
      ? worldHCandidate.xyz / safeWorldW
      : vec3(0.0);
  bool worldPosCandidateValid = worldHCandidateValid &&
      validVec3(worldPosCandidate);
  vec3 safeWorldPos = worldPosCandidateValid
      ? worldPosCandidate : vec3(0.0);
  vec4 viewHCandidate = vec4(safeWorldPos, 1.0) * ubo.u_view;
  bool viewHCandidateValid = validVec4(viewHCandidate);
  vec3 viewPosCandidate = viewHCandidateValid
      ? viewHCandidate.xyz : vec3(0.0);
  float viewDepthCandidate = viewHCandidateValid
      ? abs(viewHCandidate.z) : 0.0;
  bool viewDepthCandidateValid = viewHCandidateValid &&
      validFloat(viewDepthCandidate);
  vec3 worldDx = dFdx(safeWorldPos);
  vec3 worldDy = dFdy(safeWorldPos);
  vec3 viewDx = dFdx(viewPosCandidate);
  vec3 viewDy = dFdy(viewPosCandidate);

  if (!validFloat(depth)) {
    o_color = col;
    return;
  }

  // 仅对主世界 viewport 区域做阴影处理，避免影响 UI/空白区域（例如底部面板）。
  if (!viewportValid || float(pix.x) < vpMin.x || float(pix.y) < vpMin.y ||
      float(pix.x) >= (vpMin.x + vpSize.x) ||
      float(pix.y) >= (vpMin.y + vpSize.y)) {
    o_color = col;
    return;
  }

  if (!depthRangeValid) {
    o_color = col;
    return;
  }
  float zLo = min(safeMinZ, safeMaxZ);
  float zHi = max(safeMinZ, safeMaxZ);
  if (depth < zLo - 1e-5 || depth > zHi + 1e-5) {
    o_color = col;
    return;
  }
  // Projection-derived far endpoint handles reversed projection and reversed
  // viewport MinZ/MaxZ independently. If it cannot be inferred, disable this
  // optional receiver pass rather than guessing that zHi is the clear value.
  if (ubo.u_depthContract.y <= 0.5) {
    o_color = col;
    return;
  }
  float clearRaw = ubo.u_depthContract.x;
  float clearEpsilon = max(0.5 * ubo.u_depthContract.z, 1.0e-7);
  if (abs(depth - clearRaw) <= clearEpsilon) {
    o_color = col;
    return;
  }
  float depthN = depthNCandidate;

  bool debugModeInputValid = validFloat(ubo.u_params2.z) &&
      ubo.u_params2.z >= 0.0 && ubo.u_params2.z <= 9.0;
  int debugMode = 0;
  if (debugModeInputValid)
    debugMode = int(ubo.u_params2.z);
  if (debugMode == 3) {
    o_color = vec4(vec3(depthN), 1.0);
    return;
  }

  float strength = clamp(ubo.u_params.x, 0.0, 1.0);
  if (debugMode == 0 && strength <= 1e-4 && lights.u_count == 0u) {
    o_color = col;
    return;
  }

  // If W is invalid, keep original color to avoid NaNs and screen-space tearing.
  if (!worldHCandidateValid) {
    o_color = col;
    return;
  }
  vec3 worldPos = worldPosCandidate;
  if (!worldPosCandidateValid) {
    o_color = col;
    return;
  }

  if (!viewHCandidateValid) {
    o_color = col;
    return;
  }
  // 兼容 RH/LH：部分投影会让“前方深度”为 -Z，这里取绝对值用于级联选择与过渡。
  float viewDepth = viewDepthCandidate;
  float farSplit = max(max(ubo.u_splitFar.x, ubo.u_splitFar.y),
                       max(ubo.u_splitFar.z, ubo.u_splitFar.w));
  if (!viewDepthCandidateValid) {
    o_color = col;
    return;
  }
  bool pointLightsEnabled = ubo.u_params2.w > 0.5 && lights.u_count > 0u;
  bool sunShadowCoverage =
      validFloat(farSplit) && farSplit > 1e-4 &&
      viewDepth <= farSplit + max(64.0, farSplit * 0.05);
  // The receiver pass also owns point lights. CSM coverage ending must only
  // disable the sun shadow; returning here used to hard-cut point lighting and
  // its cube shadow at the directional shadow distance.
  if (!sunShadowCoverage) {
    strength = 0.0;
    if (!pointLightsEnabled && debugMode == 0) {
      o_color = col;
      return;
    }
  }

  // Debug outputs
  if (debugMode == 1) {
    // Cascade visualization
    if (!directionalCsmParamsValid()) {
      o_color = col;
      return;
    }
    int cascadeCount = int(ubo.u_params.w);
    float splits[4];
    splits[0] = ubo.u_splitFar.x;
    splits[1] = ubo.u_splitFar.y;
    splits[2] = ubo.u_splitFar.z;
    splits[3] = ubo.u_splitFar.w;
    int c = cascadeCount - 1;
    for (int i = 0; i < cascadeCount; i++) {
      if (viewDepth <= splits[i]) {
        c = i;
        break;
      }
    }
    vec3 colors[4];
    colors[0] = vec3(1.0, 0.2, 0.2);
    colors[1] = vec3(0.2, 1.0, 0.2);
    colors[2] = vec3(0.2, 0.4, 1.0);
    colors[3] = vec3(1.0, 1.0, 0.2);
    o_color = vec4(colors[c], 1.0);
    return;
  }

  const bool prepassEnabled = false;
  float receiverMode = ubo.u_params5.w;
  float normalBiasScale = max(ubo.u_params5.x, 0.0);
  float rimIntensity = max(ubo.u_params5.y, 0.0);
  float rimPower = max(ubo.u_params5.z, 0.1);
  float biasExtra = 0.0;
  vec3 viewPos = viewPosCandidate;
  bool needNormal = strength > 1e-4 || pointLightsEnabled ||
                    receiverMode > 0.5 || rimIntensity > 1e-4;
  vec3 normV = vec3(0.0, 0.0, 1.0);
  if (needNormal) {
    normV = computeViewNormal(viewPos, viewDx, viewDy);
  }
  vec3 lightDirV = vec3(0.0, 0.0, 1.0);
  if (needNormal) {
    lightDirV = normalize((vec4(ubo.u_sunDir.xyz, 0.0) * ubo.u_view).xyz);
  }
  float viewGrazingFactor = needNormal
      ? computeReceiverGrazingFactor(normV, viewPos)
      : 0.0;
  float lightGrazingFactor = needNormal
      ? computeLightGrazingFactor(normV, lightDirV)
      : 0.0;
  float wallStabilityFactor = needNormal
      ? computeWallStabilityFactor(normV, viewPos, lightDirV)
      : 0.0;
  float wallFactor = needNormal ? computeWallReceiverFactor(normV) : 0.0;
  float wallFilterWeight = computeWallFilterWeight(
      wallFactor, wallStabilityFactor, lightGrazingFactor,
      viewGrazingFactor);
  bool directionalCsmValid = directionalCsmParamsValid();
  if (directionalCsmValid && !prepassEnabled && receiverMode > 0.5 &&
      normalBiasScale > 0.0) {
    float ndotl = abs(dot(normV, lightDirV));

    // Keep non-zero bias in far cascades to prevent wall-striping acne.
    float depthRatio = clamp(viewDepth / max(ubo.u_splitFar.w, 1e-4), 0.0, 1.0);
    const float minFarWeight = 0.35;
    float normalBiasWeight = mix(1.0, minFarWeight, depthRatio * depthRatio);
    float wallBiasDampen = mix(1.0, 0.45, wallStabilityFactor);
    wallBiasDampen = mix(
        wallBiasDampen, min(wallBiasDampen, 0.40), wallFilterWeight);
    float finalNormalScale = normalBiasScale * normalBiasWeight * wallBiasDampen;

    biasExtra = finalNormalScale * (1.0 - ndotl);
    if (receiverMode > 1.5) {
      float slope = sqrt(max(1.0 - ndotl * ndotl, 0.0));
      biasExtra += finalNormalScale * 0.35 * slope;
    }

    // Cap extra bias to avoid wall-contact shadow loss (Peter-Panning).
    float baseReceiverBias = max(ubo.u_params2.x, 0.0);
    float texelBiasFloor = 2.5 * ubo.u_params.z;
    float extraBiasMax = max(baseReceiverBias * 0.75, texelBiasFloor);
    float wallBiasCap = max(baseReceiverBias * 0.65, texelBiasFloor * 1.25);
    extraBiasMax = mix(extraBiasMax, wallBiasCap, wallStabilityFactor);
    float stableBiasCap =
        max(baseReceiverBias * 0.55, texelBiasFloor * 1.35);
    extraBiasMax = mix(
        extraBiasMax, min(extraBiasMax, stableBiasCap), wallFilterWeight);
    biasExtra = clamp(biasExtra, 0.0, extraBiasMax);
  }

  // DirectInline uses a deterministic, zero-centroid paired kernel. A
  // periodic world-coordinate rotation field turns smooth sun motion into
  // visible stripes, and true spatiotemporal noise is only valid after the
  // temporal history contract is complete.
  vec2 pcfRot = vec2(1.0, 0.0);

  float vis = 1.0;
  if (directionalCsmValid && (debugMode == 2 || strength > 1e-4)) {
    float currVis = computeShadowVisibility(
        worldPos, worldDx, worldDy, viewDepth, biasExtra, pcfRot,
        wallFilterWeight);

    vis = validFloat(currVis) ? clamp(currVis, 0.0, 1.0) : 1.0;

    if (debugMode == 2) {
      o_color = vec4(vec3(vis), 1.0);
      return;
    }
  }

  vis = validFloat(vis) ? clamp(vis, 0.0, 1.0) : 1.0;

  vec3 strengthRgb = clamp(strength * ubo.u_shadowTint.rgb, 0.0, 1.0);
  vec3 mul = vec3(1.0) - strengthRgb + strengthRgb * vis;
  vec3 baseColor = col.rgb * mul;
  vec3 rimAdd = vec3(0.0);
  if (rimIntensity > 1e-4 && needNormal) {
    vec3 viewDirV = normalize(-viewPos);
    float ndv = clamp(dot(normV, viewDirV), 0.0, 1.0);
    float rim = pow(1.0 - ndv, rimPower);
    rimAdd = baseColor * (rimIntensity * rim);
  }

#include "wlc_point_receiver_tail.glsl"
}
