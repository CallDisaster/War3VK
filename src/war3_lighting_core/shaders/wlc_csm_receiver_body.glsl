// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
// 由 tests/port_shaders.py 从 WarVK 的 war3_shadow_receiver.frag 生成，不要手改。
// 与原文只差资源写法：DXVK 的全局采样器数组换成普通的组合图像采样器。

bool validFloat(float v) {
  return (v == v) && abs(v) < 1.0e20;
}

bool validVec2(vec2 v) {
  return validFloat(v.x) && validFloat(v.y);
}

bool validVec3(vec3 v) {
  return validFloat(v.x) && validFloat(v.y) && validFloat(v.z);
}

bool validVec4(vec4 v) {
  return validFloat(v.x) && validFloat(v.y) &&
         validFloat(v.z) && validFloat(v.w);
}

// These values become texture offsets, array-loop bounds, and (after the
// proof below) integer cascade/kernel selectors. Keep the proof shared with
// the visibility prepass so a malformed UBO always means "no directional
// shadow", never an undefined float-to-int conversion or sample offset.
bool directionalCsmParamsValid() {
  return validFloat(ubo.u_params.w) &&
         ubo.u_params.w >= 1.0 && ubo.u_params.w <= 4.0 &&
         validFloat(ubo.u_params.z) && ubo.u_params.z > 0.0 &&
         validFloat(ubo.u_params6.x) &&
         ubo.u_params6.x >= 0.0 && ubo.u_params6.x <= 3.0 &&
         validFloat(ubo.u_params6.z) &&
         ubo.u_params6.z >= 0.0 && ubo.u_params6.z <= 1.0;
}

float shadowMapDepth(uint cascadeIndex, vec2 uv) {
  return texture(
    u_shadowRaw,
    vec3(uv, float(cascadeIndex))).r;
}

float manualShadowCompareLinear2x2(uint cascadeIndex, vec2 uv,
                                   float refDepth) {
  ivec3 extent = textureSize(
    u_shadowRaw,
    0);
  if (any(lessThanEqual(extent, ivec3(0))))
    return 1.0;

  int layer = clamp(int(cascadeIndex), 0, extent.z - 1);
  vec2 texelPosition = uv * vec2(extent.xy) - vec2(0.5);
  ivec2 base = ivec2(floor(texelPosition));
  vec2 weight = fract(texelPosition);
  ivec2 p00 = clamp(base, ivec2(0), extent.xy - ivec2(1));
  ivec2 p10 = clamp(base + ivec2(1, 0), ivec2(0),
                    extent.xy - ivec2(1));
  ivec2 p01 = clamp(base + ivec2(0, 1), ivec2(0),
                    extent.xy - ivec2(1));
  ivec2 p11 = clamp(base + ivec2(1, 1), ivec2(0),
                    extent.xy - ivec2(1));
  float v00 = refDepth <= texelFetch(
      u_shadowRaw,
      ivec3(p00, layer), 0).r
      ? 1.0 : 0.0;
  float v10 = refDepth <= texelFetch(
      u_shadowRaw,
      ivec3(p10, layer), 0).r
      ? 1.0 : 0.0;
  float v01 = refDepth <= texelFetch(
      u_shadowRaw,
      ivec3(p01, layer), 0).r
      ? 1.0 : 0.0;
  float v11 = refDepth <= texelFetch(
      u_shadowRaw,
      ivec3(p11, layer), 0).r
      ? 1.0 : 0.0;
  return mix(mix(v00, v10, weight.x),
             mix(v01, v11, weight.x), weight.y);
}

float shadowCompare(uint cascadeIndex, vec2 uv, float refDepth) {
  if (p_shadowCompareMode == 2u)
    return manualShadowCompareLinear2x2(cascadeIndex, uv, refDepth);
  return texture(
    u_shadowCompare,
    vec4(uv, float(cascadeIndex), refDepth));
}

float casterMaskValue(uint cascadeIndex, vec2 uv) {
  if (ubo.u_viewportZ.z <= 0.5)
    return 0.0;
  return texture(
    u_casterMask,
    vec3(uv, float(cascadeIndex))).r;
}

bool isTerrainMaskedOccluder(uint cascadeIndex, vec2 uv, float refDepth) {
  if (ubo.u_viewportZ.z <= 0.5)
    return false;
  if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)
    return false;

  float blockerDepth = shadowMapDepth(cascadeIndex, uv);
  float eps = max(ubo.u_viewportZ.w, 0.0);
  if (refDepth <= blockerDepth + eps)
    return false;
  return casterMaskValue(cascadeIndex, uv) > 0.5;
}

const vec2 kPoisson16[16] = vec2[](
  vec2(-0.94201624, -0.39906216),
  vec2( 0.94201624,  0.39906216),
  vec2( 0.94558609, -0.76890725),
  vec2(-0.94558609,  0.76890725),
  vec2(-0.09418410, -0.92938870),
  vec2( 0.09418410,  0.92938870),
  vec2( 0.34495938,  0.29387760),
  vec2(-0.34495938, -0.29387760),
  vec2(-0.91588581,  0.45771432),
  vec2( 0.91588581, -0.45771432),
  vec2(-0.81544232, -0.87912464),
  vec2( 0.81544232,  0.87912464),
  vec2(-0.38277543,  0.27676845),
  vec2( 0.38277543, -0.27676845),
  vec2( 0.97484398,  0.75648379),
  vec2(-0.97484398, -0.75648379)
);

const vec2 kPoisson25[25] = vec2[](
  vec2(-0.978698, -0.088412),
  vec2(-0.826476,  0.623303),
  vec2(-0.695914, -0.675318),
  vec2(-0.243678,  0.914799),
  vec2(-0.073406, -0.879112),
  vec2( 0.265552, -0.421003),
  vec2( 0.347605,  0.172336),
  vec2( 0.850872,  0.325923),
  vec2( 0.980188, -0.256911),
  vec2( 0.489165, -0.732877),
  vec2(-0.382158, -0.159902),
  vec2(-0.143106,  0.196586),
  vec2( 0.087301,  0.520475),
  vec2( 0.179114, -0.156230),
  vec2( 0.256418,  0.873281),
  vec2(-0.408780,  0.551319),
  vec2(-0.782120, -0.272922),
  vec2(-0.625204,  0.111715),
  vec2( 0.413259, -0.411552),
  vec2( 0.912811,  0.002185),
  vec2( 0.480792,  0.642580),
  vec2(-0.177945, -0.632366),
  vec2(-0.701787, -0.511294),
  vec2( 0.020200, -0.310701),
  vec2( 0.693711, -0.211191)
);

vec2 rotateVec2(vec2 v, vec2 rot) {
  return vec2(v.x * rot.x - v.y * rot.y, v.x * rot.y + v.y * rot.x);
}

// Every PCF kernel is a weighted average of depth comparisons against texels
// inside the 4x4 block around the receiver. When all of them give the same
// answer the average is exactly 0 or 1, so the taps can be skipped: at most
// four gathers replace the whole kernel on fully lit or fully shadowed pixels.
bool shadowKernelIsUniform(uint cascadeIndex, vec2 uv, float refDepth,
                           float radiusTexel, float kernel, vec2 gradient,
                           bool gradientValid, out float visibility) {
  visibility = 1.0;
  // Longest per-axis tap offset: two radii for the 5x5 grid, at most 1.25
  // radii for the others under any kernel rotation.
  float reach = max(radiusTexel, 0.0) *
      ((kernel >= 0.5 && kernel < 1.5) ? 2.0 : 1.25);
  float invRes = ubo.u_params.z;
  float margin = 3.0 * invRes;
  // Taps outside the map count as lit, so stay clear of its border.
  if (!(reach <= 1.0) || !(invRes > 0.0) ||
      uv.x < margin || uv.x > 1.0 - margin ||
      uv.y < margin || uv.y > 1.0 - margin)
    return false;

  float slack = gradientValid
      ? (abs(gradient.x) + abs(gradient.y)) * reach * invRes * 1.01
      : 0.0;
  float litFrom = refDepth + slack;
  float shadowBelow = refDepth - slack;
  float lowest = 1.0;
  float highest = 0.0;
  for (int y = -1; y <= 1; y += 2) {
    for (int x = -1; x <= 1; x += 2) {
      vec4 depths = textureGather(
        u_shadowRaw,
        vec3(uv + vec2(float(x), float(y)) * invRes, float(cascadeIndex)));
      lowest = min(lowest, min(min(depths.x, depths.y), min(depths.z, depths.w)));
      highest = max(highest, max(max(depths.x, depths.y), max(depths.z, depths.w)));
      if (lowest < litFrom && highest >= shadowBelow)
        return false;
    }
  }
  visibility = lowest >= litFrom ? 1.0 : 0.0;
  return true;
}

float computeCascadeBiasScale(int cascadeIndex, int cascadeCount, float scaleParam) {
  float t = (cascadeCount > 1) ? float(cascadeIndex) / float(cascadeCount - 1) : 0.0;
  // 远级联偏置放大过大时容易出现“接触阴影丢失（脚底缺阴影）”。
  // 将最大倍率从 4.0（1+3*t）收敛到 3.0（1+2*t），减轻远级联 Peter-Panning。
  float target = 1.0 + 2.0 * t;
  float k = clamp(scaleParam, 0.0, 1.0);
  return mix(1.0, target, k);
}

float computeCascadePcfRadius(float baseRadiusTexel, int cascadeIndex, int cascadeCount, float scaleParam) {
  float scale = computeCascadeBiasScale(cascadeIndex, cascadeCount, scaleParam);
  return baseRadiusTexel / max(scale, 1e-6);
}

bool computeReceiverPlaneDepthGradient(vec4 lightClip, mat4 lightViewProj,
                                       vec3 worldDx, vec3 worldDy,
                                       out vec2 gradient) {
  gradient = vec2(0.0);
  if (!validVec4(lightClip) || abs(lightClip.w) < 1.0e-6 ||
      !validVec3(worldDx) || !validVec3(worldDy))
    return false;

  vec4 lightDx = vec4(worldDx, 0.0) * lightViewProj;
  vec4 lightDy = vec4(worldDy, 0.0) * lightViewProj;
  if (!validVec4(lightDx) || !validVec4(lightDy))
    return false;

  float invW = 1.0 / lightClip.w;
  vec3 ndc = lightClip.xyz * invW;
  if (!validVec3(ndc))
    return false;
  vec3 ndcDx = (lightDx.xyz - ndc * lightDx.w) * invW;
  vec3 ndcDy = (lightDy.xyz - ndc * lightDy.w) * invW;
  if (!validVec3(ndcDx) || !validVec3(ndcDy))
    return false;

  // The shadow texture flips NDC Y, so its differential must be flipped too.
  vec2 uvDx = vec2(0.5 * ndcDx.x, -0.5 * ndcDx.y);
  vec2 uvDy = vec2(0.5 * ndcDy.x, -0.5 * ndcDy.y);
  float determinant = uvDx.x * uvDy.y - uvDx.y * uvDy.x;
  if (!validFloat(determinant) || abs(determinant) < 1.0e-10)
    return false;

  gradient = vec2(
      (ndcDx.z * uvDy.y - uvDx.y * ndcDy.z) / determinant,
      (uvDx.x * ndcDy.z - ndcDx.z * uvDy.x) / determinant);
  return validFloat(gradient.x) && validFloat(gradient.y);
}

bool receiverPlaneKernelValid(vec2 gradient, float maxAbsOffsetUv) {
  if (!validFloat(gradient.x) || !validFloat(gradient.y) ||
      !validFloat(maxAbsOffsetUv) || maxAbsOffsetUv < 0.0)
    return false;
  // Reject discontinuities and degenerate reconstructed planes as one whole
  // kernel. 0.25% of normalized cascade depth is deliberately conservative;
  // a rejected proof uses the historical centre reference for every tap.
  const float kMaxReceiverPlaneDepthDelta = 0.0025;
  float worstDepthDelta =
      (abs(gradient.x) + abs(gradient.y)) * maxAbsOffsetUv;
  return validFloat(worstDepthDelta) &&
         worstDepthDelta <= kMaxReceiverPlaneDepthDelta;
}

float receiverPlaneTapReference(float centerReference, vec2 tapOffsetUv,
                                vec2 gradient, bool kernelValid) {
  float reference = kernelValid
      ? centerReference + dot(gradient, tapOffsetUv)
      : centerReference;
  return clamp(reference, 0.0, 1.0);
}

// PCSS searches raw shadow depth for blockers, then the final PCF below uses
// comparison sampling. Keeping this helper identical in the direct receiver
// and visibility prepass prevents TAA from changing the CSM penumbra model.
float computePcssRadius(uint cascadeIndex, vec2 uv, float refDepth,
                        vec2 receiverPlaneGradient,
                        bool receiverPlaneValid) {
  float radius = validFloat(ubo.u_params.y)
      ? max(ubo.u_params.y, 0.0) : 0.0;
  bool pcssEnabled = validFloat(ubo.u_params3.z) &&
      ubo.u_params3.z > 0.5;
  if (!pcssEnabled)
    return radius;

  float invRes = ubo.u_params.z;
  float searchRadius = max(ubo.u_params3.w, 0.0);
  float minRadius = max(ubo.u_params4.x, 0.0);
  float maxRadius = max(ubo.u_params4.y, minRadius);
  float depthScale = ubo.u_params4.z;
  if (!validFloat(ubo.u_params6.z) || ubo.u_params6.z < 0.0 ||
      ubo.u_params6.z > 1.0)
    return radius;
  int searchExtent = ubo.u_params6.z > 0.5 ? 2 : 1;
  if (!validFloat(invRes) || invRes <= 0.0 ||
      !validFloat(searchRadius) || !validFloat(minRadius) ||
      !validFloat(maxRadius) || !validFloat(depthScale))
    return radius;
  // World-scale penumbra (u_params4.z = -tan of the light's angular radius):
  // search radius, min and max radius are world units, and the penumbra is
  // the blocker-to-receiver distance along the light times that tangent, the
  // same width in every cascade. Both factors come from this cascade's own
  // matrix: texels per world unit across the light, and world distance along
  // the light per unit of stored depth (sheared oblique fits included).
  if (depthScale < 0.0) {
    mat4 m = ubo.u_lightViewProj[cascadeIndex];
    vec3 l = ubo.u_sunDir.xyz;
    float l2 = dot(l, l);
    float along = abs(dot(m[2].xyz, l));
    if (!(l2 > 1.0e-8) || !(along > 1.0e-12))
      return radius;
    along *= inversesqrt(l2);
    float texelPerWorld = 0.25 * (length(m[0].xyz) + length(m[1].xyz)) / invRes;
    searchRadius *= texelPerWorld;
    minRadius *= texelPerWorld;
    maxRadius *= texelPerWorld;
    depthScale = -depthScale * texelPerWorld / along;
  }

  float sum = 0.0;
  float count = 0.0;
  bool blockerPlaneValid = receiverPlaneValid && receiverPlaneKernelValid(
      receiverPlaneGradient,
      float(searchExtent) * searchRadius * invRes);
  for (int y = -searchExtent; y <= searchExtent; y++) {
    for (int x = -searchExtent; x <= searchExtent; x++) {
      vec2 offset = vec2(float(x), float(y)) * searchRadius * invRes;
      vec2 tapUv = uv + offset;
      // A blocker search may not manufacture an edge blocker by sampling the
      // clamped border outside its cascade.
      if (tapUv.x < 0.0 || tapUv.x > 1.0 ||
          tapUv.y < 0.0 || tapUv.y > 1.0)
        continue;
      float tapRef = receiverPlaneTapReference(
          refDepth, offset, receiverPlaneGradient, blockerPlaneValid);
      float depth = shadowMapDepth(cascadeIndex, tapUv);
      if (depth < tapRef) {
        sum += depth;
        count += 1.0;
      }
    }
  }
  if (count <= 0.0)
    return minRadius;
  float penumbra = (refDepth - sum / count) * depthScale;
  return clamp(minRadius + penumbra, minRadius, maxRadius);
}

float sampleShadowGrid(uint cascadeIndex, vec2 uv, float refDepth,
                       float radiusTexel, int gridRadius,
                       vec2 receiverPlaneGradient,
                       bool receiverPlaneValid) {
  if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)
    return 1.0;

  float invRes = ubo.u_params.z;
  float radius = max(radiusTexel, 0.0);
  float sum = 0.0;
  float count = 0.0;
  bool kernelPlaneValid = receiverPlaneValid && receiverPlaneKernelValid(
      receiverPlaneGradient, float(gridRadius) * radius * invRes);

  for (int y = -gridRadius; y <= gridRadius; y++) {
    for (int x = -gridRadius; x <= gridRadius; x++) {
      vec2 o = vec2(float(x), float(y)) * radius * invRes;
      vec2 tapUv = uv + o;
      // 避免边界采样把 clamp-to-edge 变成伪阴影
      if (tapUv.x < 0.0 || tapUv.x > 1.0 || tapUv.y < 0.0 || tapUv.y > 1.0)
        sum += 1.0;
      else
        sum += shadowCompare(
            cascadeIndex, tapUv,
            receiverPlaneTapReference(
                refDepth, o, receiverPlaneGradient, kernelPlaneValid));
      count += 1.0;
    }
  }
  return sum / max(count, 1.0);
}

float sampleShadowPoisson16(uint cascadeIndex, vec2 uv, float refDepth,
                            float radiusTexel, vec2 rot,
                            vec2 receiverPlaneGradient,
                            bool receiverPlaneValid) {
  if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)
    return 1.0;

  float invRes = ubo.u_params.z;
  float radius = max(radiusTexel, 0.0);
  float sum = 0.0;
  bool kernelPlaneValid = receiverPlaneValid && receiverPlaneKernelValid(
      receiverPlaneGradient, radius * invRes);

  for (int i = 0; i < 16; i++) {
    vec2 d = kPoisson16[i];
    vec2 o = rotateVec2(d, rot) * radius * invRes;
    vec2 tapUv = uv + o;
    if (tapUv.x < 0.0 || tapUv.x > 1.0 || tapUv.y < 0.0 || tapUv.y > 1.0)
      sum += 1.0;
    else
      sum += shadowCompare(
          cascadeIndex, tapUv,
          receiverPlaneTapReference(
              refDepth, o, receiverPlaneGradient, kernelPlaneValid));
  }
  return sum * (1.0 / 16.0);
}

float sampleShadowPoisson25(uint cascadeIndex, vec2 uv, float refDepth,
                            float radiusTexel, vec2 rot,
                            vec2 receiverPlaneGradient,
                            bool receiverPlaneValid) {
  if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)
    return 1.0;

  float invRes = ubo.u_params.z;
  float radius = max(radiusTexel, 0.0);
  float sum = 0.0;
  bool kernelPlaneValid = receiverPlaneValid && receiverPlaneKernelValid(
      receiverPlaneGradient, radius * invRes);

  for (int i = 0; i < 25; i++) {
    vec2 d = kPoisson25[i];
    vec2 o = rotateVec2(d, rot) * radius * invRes;
    vec2 tapUv = uv + o;
    if (tapUv.x < 0.0 || tapUv.x > 1.0 || tapUv.y < 0.0 || tapUv.y > 1.0)
      sum += 1.0;
    else
      sum += shadowCompare(
          cascadeIndex, tapUv,
          receiverPlaneTapReference(
              refDepth, o, receiverPlaneGradient, kernelPlaneValid));
  }
  return sum * (1.0 / 25.0);
}

float sampleShadowPcf(uint cascadeIndex, vec2 uv, float refDepth,
                      float radiusTexel, vec2 rot,
                      vec2 receiverPlaneGradient,
                      bool receiverPlaneValid) {
  float kernel = ubo.u_params6.x;
  if (!validFloat(kernel) || kernel < 0.0 || kernel > 3.0)
    return 1.0;
  float uniformVisibility = 1.0;
  if (shadowKernelIsUniform(cascadeIndex, uv, refDepth, radiusTexel, kernel,
                            receiverPlaneGradient, receiverPlaneValid,
                            uniformVisibility))
    return uniformVisibility;
  if (kernel >= 0.5 && kernel < 1.5)
    return sampleShadowGrid(cascadeIndex, uv, refDepth, radiusTexel, 2,
                            receiverPlaneGradient, receiverPlaneValid);
  if (kernel >= 1.5 && kernel < 2.5)
    return sampleShadowPoisson16(cascadeIndex, uv, refDepth, radiusTexel, rot,
                                 receiverPlaneGradient, receiverPlaneValid);
  if (kernel >= 2.5)
    return sampleShadowPoisson25(cascadeIndex, uv, refDepth, radiusTexel, rot,
                                 receiverPlaneGradient, receiverPlaneValid);
  return sampleShadowGrid(cascadeIndex, uv, refDepth, radiusTexel, 1,
                          receiverPlaneGradient, receiverPlaneValid);
}

vec3 computeViewNormal(vec3 viewPos, vec3 viewDx, vec3 viewDy) {
  // Use local derivatives in view-space to avoid depth-neighbor reconstruction
  // instability on steep walls/decorations.
  vec3 normV_raw = cross(viewDy, viewDx);
  float n2 = dot(normV_raw, normV_raw);
  vec3 normV =
      (n2 > 1e-14) ? (normV_raw * inversesqrt(n2)) : vec3(0.0, 0.0, 1.0);

  vec3 viewDirV = normalize(-viewPos);
  if (dot(normV, viewDirV) < 0.0)
    normV = -normV;

  return normV;
}

vec3 computeWorldUpInView() {
  vec3 worldUpV = (vec4(0.0, 0.0, 1.0, 0.0) * ubo.u_view).xyz;
  float upLen2 = dot(worldUpV, worldUpV);
  return (upLen2 > 1e-12)
      ? (worldUpV * inversesqrt(upLen2))
      : vec3(0.0, 1.0, 0.0);
}

float computeWallReceiverFactor(vec3 normV) {
  float upDot = abs(dot(normV, computeWorldUpInView()));
  return smoothstep(0.15, 0.75, 1.0 - upDot);
}

float computeReceiverGrazingFactor(vec3 normV, vec3 viewPos) {
  float viewLen2 = dot(viewPos, viewPos);
  if (viewLen2 <= 1e-8)
    return 0.0;

  vec3 viewDirV = -viewPos * inversesqrt(viewLen2);
  float facing = abs(dot(normV, viewDirV));
  return 1.0 - smoothstep(0.25, 0.65, facing);
}

float computeLightGrazingFactor(vec3 normV, vec3 lightDirV) {
  float ndotl = abs(dot(normV, lightDirV));
  return 1.0 - smoothstep(0.25, 0.72, ndotl);
}

float computeWallStabilityFactor(vec3 normV, vec3 viewPos, vec3 lightDirV) {
  float wallFactor = computeWallReceiverFactor(normV);
  float viewFactor = computeReceiverGrazingFactor(normV, viewPos);
  float lightFactor = computeLightGrazingFactor(normV, lightDirV);
  return wallFactor * max(viewFactor, lightFactor);
}

float computeWallFilterWeight(float wallFactor, float wallStabilityFactor,
                              float lightGrazingFactor,
                              float viewGrazingFactor) {
  float receiverWeight = smoothstep(0.18, 0.60, wallFactor);
  float grazingWeight = smoothstep(
      0.04, 0.40,
      max(wallStabilityFactor,
          max(lightGrazingFactor, viewGrazingFactor)));
  return clamp(receiverWeight * grazingWeight, 0.0, 1.0);
}


float computeShadowVisibility(vec3 worldPos, vec3 worldDx, vec3 worldDy,
                              float viewDepth, float biasExtra, vec2 rot,
                              float wallFilterWeight) {
  if (!validVec3(worldPos) || !validVec3(worldDx) || !validVec3(worldDy) ||
      !validFloat(viewDepth) || !validFloat(biasExtra) ||
      !validFloat(wallFilterWeight))
    return 1.0;
  if (!directionalCsmParamsValid() ||
      !validFloat(ubo.u_params2.x) ||
      !validFloat(ubo.u_params2.y) || !validFloat(ubo.u_params4.w) ||
      !validFloat(ubo.u_params6.w))
    return 1.0;
  int cascadeCount = int(ubo.u_params.w);

  float splits[4];
  splits[0] = ubo.u_splitFar.x;
  splits[1] = ubo.u_splitFar.y;
  splits[2] = ubo.u_splitFar.z;
  splits[3] = ubo.u_splitFar.w;
  for (int i = 0; i < cascadeCount; i++) {
    if (!validFloat(splits[i]))
      return 1.0;
  }

  int c0 = cascadeCount - 1;
  for (int i = 0; i < cascadeCount; i++) {
    if (viewDepth <= splits[i]) {
      c0 = i;
      break;
    }
  }

  float baseBias = max(ubo.u_params2.x, 0.0) + max(biasExtra, 0.0);
  float blendRange = max(ubo.u_params2.y, 0.0);
  float cascadeBiasScale = max(ubo.u_params4.w, 0.0);
  float pcfCascadeRadiusScale = max(ubo.u_params6.w, 0.0);

  vec4 p = vec4(worldPos, 1.0);

  // Sample primary cascade
  vec4 l0 = p * ubo.u_lightViewProj[c0];
  // Outside the light clip volume: treat as fully lit
  if (!validVec4(l0) || l0.w <= 0.0)
    return 1.0;
  vec3 n0 = l0.xyz / l0.w;
  if (!validVec3(n0) || n0.z < 0.0 || n0.z > 1.0)
    return 1.0;
  // Shadow map is rendered with a negative viewport height (DXVK/D3D style),
  // which flips NDC-Y. Vulkan texture coordinates use top-left origin, so
  // convert NDC->UV with an explicit Y flip.
  vec2 uv0 = n0.xy * 0.5 + 0.5;
  uv0.y = 1.0 - uv0.y;
  if (uv0.x < 0.0 || uv0.x > 1.0 || uv0.y < 0.0 || uv0.y > 1.0)
    return 1.0;
  float bias0 = baseBias * computeCascadeBiasScale(c0, cascadeCount, cascadeBiasScale);
  // 关键修复：
  // 之前 refDepth<0 直接返回全亮，会在高视角/远级联下把接触阴影“截掉一块”。
  // 这里改为 clamp，避免底部阴影突然消失。
  float ref0 = clamp(n0.z - bias0, 0.0, 1.0);
  vec2 receiverPlaneGradient0 = vec2(0.0);
  bool receiverPlaneValid0 = computeReceiverPlaneDepthGradient(
      l0, ubo.u_lightViewProj[c0], worldDx, worldDy,
      receiverPlaneGradient0);
  if (isTerrainMaskedOccluder(uint(c0), uv0, ref0))
    return 1.0;

  float radius0 = computePcssRadius(
      uint(c0), uv0, ref0, receiverPlaneGradient0, receiverPlaneValid0);
  radius0 = computeCascadePcfRadius(radius0, c0, cascadeCount, pcfCascadeRadiusScale);
  // Wall stabilization is a continuous radius adjustment on the same PCF
  // kernel. Snapping the receiver UV or switching filter families introduces
  // whole-texel jumps as camera/sun motion crosses a classification boundary.
  radius0 = mix(radius0, max(radius0, 1.50), wallFilterWeight);
  float vis0 = sampleShadowPcf(
      uint(c0), uv0, ref0, radius0, rot,
      receiverPlaneGradient0, receiverPlaneValid0);

  // Blend into next cascade to hide seams
  if (blendRange > 0.0 && c0 < cascadeCount - 1) {
    float far0 = splits[c0];
    float t = clamp((viewDepth - (far0 - blendRange)) / blendRange, 0.0, 1.0);
    float w = t * t * (3.0 - 2.0 * t);
    // Outside the blend band the next cascade has no weight.
    if (w <= 0.0)
      return vis0;

    int c1 = c0 + 1;
    vec4 l1 = p * ubo.u_lightViewProj[c1];
    if (!validVec4(l1) || l1.w <= 0.0)
      return vis0;
    vec3 n1 = l1.xyz / l1.w;
    if (!validVec3(n1) || n1.z < 0.0 || n1.z > 1.0)
      return vis0;
    vec2 uv1 = n1.xy * 0.5 + 0.5;
    uv1.y = 1.0 - uv1.y;
    if (uv1.x < 0.0 || uv1.x > 1.0 || uv1.y < 0.0 || uv1.y > 1.0)
      return vis0;
    float bias1 = baseBias * computeCascadeBiasScale(c1, cascadeCount, cascadeBiasScale);
    float ref1 = clamp(n1.z - bias1, 0.0, 1.0);
    vec2 receiverPlaneGradient1 = vec2(0.0);
    bool receiverPlaneValid1 = computeReceiverPlaneDepthGradient(
        l1, ubo.u_lightViewProj[c1], worldDx, worldDy,
        receiverPlaneGradient1);
    float radius1 = computePcssRadius(
        uint(c1), uv1, ref1, receiverPlaneGradient1, receiverPlaneValid1);
    radius1 = computeCascadePcfRadius(radius1, c1, cascadeCount, pcfCascadeRadiusScale);
    radius1 = mix(radius1, max(radius1, 1.50), wallFilterWeight);
    float vis1 = 1.0;
    if (!isTerrainMaskedOccluder(uint(c1), uv1, ref1)) {
      vis1 = sampleShadowPcf(
          uint(c1), uv1, ref1, radius1, rot,
          receiverPlaneGradient1, receiverPlaneValid1);
    }

    return mix(vis0, vis1, w);
  }

  return vis0;
}
