// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
// 由 tests/port_shaders.py 从 WarVK 的 war3_shadow_receiver.frag 生成，不要手改。
// 与原文只差资源写法：DXVK 的全局采样器数组换成普通的组合图像采样器。
// 另外，像素中心和第 0 行的 NDC 方向改取与 main 相同的特化常量（WLC_PIXEL_CENTER、WLC_ROW0_IS_NDC_TOP）。

// A nearest-filtered cubemap lookup does not return the depth located on the
// continuous input ray. It returns the depth stored at one quantized face
// texel. Reconstruct that texel's centre ray so receiver-plane depth and the
// fetched caster depth use the exact same radial direction.
vec3 pointCubeNearestTexelRay(vec3 direction, float cubeResolution) {
  vec3 axis = abs(direction);
  float major = 0.0;
  vec2 faceSt = vec2(0.0);
  int face = 0;

  // Match the Vulkan cube face table. Z > Y > X is deterministic for exact
  // ties; the reconstructed centre ray lies strictly inside the selected face
  // so the subsequent texture lookup cannot choose a different tie outcome.
  if (axis.z >= axis.y && axis.z >= axis.x) {
    major = max(axis.z, 1.0e-12);
    if (direction.z >= 0.0) {
      face = 4;
      faceSt = vec2(direction.x, -direction.y) / major;
    } else {
      face = 5;
      faceSt = vec2(-direction.x, -direction.y) / major;
    }
  } else if (axis.y >= axis.x) {
    major = max(axis.y, 1.0e-12);
    if (direction.y >= 0.0) {
      face = 2;
      faceSt = vec2(direction.x, direction.z) / major;
    } else {
      face = 3;
      faceSt = vec2(direction.x, -direction.z) / major;
    }
  } else {
    major = max(axis.x, 1.0e-12);
    if (direction.x >= 0.0) {
      face = 0;
      faceSt = vec2(-direction.z, -direction.y) / major;
    } else {
      face = 1;
      faceSt = vec2(direction.z, -direction.y) / major;
    }
  }

  cubeResolution = max(cubeResolution, 1.0);
  vec2 uv = clamp(faceSt * 0.5 + vec2(0.5), vec2(0.0), vec2(1.0));
  vec2 texel = clamp(floor(uv * cubeResolution), vec2(0.0),
                     vec2(cubeResolution - 1.0));
  vec2 texelSt = ((texel + vec2(0.5)) / cubeResolution) * 2.0 - 1.0;

  if (face == 0)
    return vec3(1.0, -texelSt.y, -texelSt.x);
  if (face == 1)
    return vec3(-1.0, -texelSt.y, texelSt.x);
  if (face == 2)
    return vec3(texelSt.x, 1.0, texelSt.y);
  if (face == 3)
    return vec3(texelSt.x, -1.0, -texelSt.y);
  if (face == 4)
    return vec3(texelSt.x, -texelSt.y, 1.0);
  return vec3(-texelSt.x, -texelSt.y, -1.0);
}

float samplePointShadowPcf(uint lightIndex, vec3 dir, float currentDist,
                           float shadowRange, float biasBase,
                           vec3 receiverNormalWorld,
                           float receiverNormalConfidence) {
  float dirLenSq = dot(dir, dir);
  if (!validFloat(dirLenSq) || dirLenSq <= 1.0e-12 ||
      !validFloat(currentDist) || !validFloat(shadowRange) ||
      currentDist < 0.0 || shadowRange <= 1.0e-4)
    return 1.0;

  vec3 dirN = dir * inversesqrt(dirLenSq);
  vec3 refUp = (abs(dirN.y) < 0.99) ? vec3(0.0, 1.0, 0.0)
                                     : vec3(1.0, 0.0, 0.0);
  vec3 tangent = normalize(cross(refUp, dirN));
  vec3 bitangent = normalize(cross(dirN, tangent));

  float distRatio = clamp(currentDist / max(shadowRange, 1e-4), 0.0, 1.0);
  float cubeResolution = max(float(textureSize(
    u_pointShadow,
    0).x), 1.0);
  // A cube texel subtends 2/R only at a face centre. Reusing that centre
  // footprint at edges/corners over-blurs PCF and inflates world-space bias by
  // as much as ~2.1x. The major-axis factor is a conservative scalar
  // approximation to the face Jacobian: exact at the centre and much closer
  // at seams while keeping the circular kernel orientation-independent.
  float cubeMajor = max(max(abs(dirN.x), abs(dirN.y)), abs(dirN.z));
  float texelAngle = (2.0 * cubeMajor) / cubeResolution;
  float pcfNear = clamp(pointShadow.u_filterParams.x, 0.0, 4.0);
  float pcfFar = clamp(pointShadow.u_filterParams.y, pcfNear, 6.0);
  float pcfRadius = texelAngle * mix(pcfNear, pcfFar, distRatio);

  // Zero-centred concentric disk. The previous random set put most taps near
  // the outer rim (mean r^2 ~= 0.85), which over-blurred a nominal one-texel
  // kernel and could shift a thin blocker edge. These paired rings integrate
  // the texel footprint without a directional centroid bias (mean r^2 ~= 0.47).
  const vec2 taps[16] = vec2[](
    vec2( 0.250000,  0.000000), vec2( 0.000000,  0.250000),
    vec2(-0.250000,  0.000000), vec2( 0.000000, -0.250000),
    vec2( 0.461940,  0.191342), vec2(-0.191342,  0.461940),
    vec2(-0.461940, -0.191342), vec2( 0.191342, -0.461940),
    vec2( 0.530330,  0.530330), vec2(-0.530330,  0.530330),
    vec2(-0.530330, -0.530330), vec2( 0.530330, -0.530330),
    vec2( 0.382683,  0.923880), vec2(-0.923880,  0.382683),
    vec2(-0.382683, -0.923880), vec2( 0.923880, -0.382683)
  );

  // Point shadow caster writes linear distance / range to the depth cube.
  // Keep the receiver in the same domain; the older perspective-depth reverse
  // formula made the cube map look permanently lit on many face/orientation cases.
  float currentDepth = clamp(currentDist / max(shadowRange, 1e-4), 0.0, 1.0);
  float texelWorld = texelAngle * currentDist;
  float texelBiasScale = clamp(pointShadow.u_filterParams.z, 0.0, 1.0);
  // Keep a small residual depth bias for quantization. When a reconstructed
  // receiver plane is trustworthy, every tap compares against the exact
  // intersection on the quantized cube-texel ray. If that proof is unavailable
  // (most often at grazing surfaces and silhouettes), use one conservative,
  // bounded slope fallback for the entire kernel. Mixing exact plane taps with
  // uncorrected centre-depth taps creates coherent moire bands.
  float biasWorld = max(biasBase, 0.0) +
                    texelWorld * texelBiasScale;
  float biasDepth = clamp(biasWorld / max(shadowRange, 1.0), 0.0, 0.01);
  float normalLenSq = dot(receiverNormalWorld, receiverNormalWorld);
  bool receiverNormalValid =
      validFloat(normalLenSq) && normalLenSq > 1.0e-8 &&
      receiverNormalConfidence > 0.20;
  vec3 receiverNormal = receiverNormalValid
      ? receiverNormalWorld * inversesqrt(normalLenSq)
      : -dirN;
  if (dot(receiverNormal, dirN) > 0.0)
    receiverNormal = -receiverNormal;
  float receiverCosine = receiverNormalValid
      ? clamp(-dot(receiverNormal, dirN), 0.0, 1.0)
      : 0.0;
  float receiverCosineSafe = max(receiverCosine, 0.20);
  float receiverSlope = receiverNormalValid
      ? sqrt(max(1.0 - receiverCosineSafe * receiverCosineSafe, 0.0)) /
            receiverCosineSafe
      : 4.0;
  float fallbackSlopeScale = 1.0 + 0.75 * min(receiverSlope, 4.0);
  float fallbackBiasWorld = max(biasBase, 0.0) +
                            texelWorld * texelBiasScale * fallbackSlopeScale;
  float fallbackBiasDepth = clamp(
      fallbackBiasWorld / max(shadowRange, 1.0), 0.0, 0.01);
  float planeNumerator = dot(receiverNormal, dir);
  bool receiverPlaneValid = receiverNormalValid &&
      validFloat(planeNumerator) &&
      planeNumerator < -0.12 * max(currentDist, 1.0e-4);
  float visible = 0.0;

  for (int i = 0; i < 16; ++i) {
    // Cube lookup is homogeneous in its xyz coordinate and this texture has a
    // single mip. Normalizing every tap therefore cannot change the sampled
    // direction, but costs 16 reciprocal-square-roots per shaded light.
    vec3 sampleDir =
      dirN + (tangent * taps[i].x + bitangent * taps[i].y) * pcfRadius;
    vec3 texelRay = pointCubeNearestTexelRay(
        sampleDir, cubeResolution);
    float receiverDepth = currentDepth;
    float tapBiasDepth = receiverPlaneValid ? biasDepth : fallbackBiasDepth;
    if (receiverPlaneValid) {
      float texelRayLenSq = dot(texelRay, texelRay);
      float planeDenominator = dot(receiverNormal, texelRay);
      if (validFloat(texelRayLenSq) && texelRayLenSq > 1.0e-8 &&
          validFloat(planeDenominator) && planeDenominator < -0.08) {
        // The nearest lookup and receiver reference must name the same cube
        // texel-centre ray. Using the continuous tap here creates a signed,
        // quantized depth residual that becomes coherent grazing-angle bands.
        float texelRayLength = sqrt(texelRayLenSq);
        float receiverPlaneDistance =
            planeNumerator * texelRayLength / planeDenominator;
        if (validFloat(receiverPlaneDistance) &&
            receiverPlaneDistance >= 0.0) {
          receiverDepth = clamp(
              receiverPlaneDistance / max(shadowRange, 1.0e-4), 0.0, 1.0);
        } else {
          // Exact-plane mode is kernel-wide. A numerically invalid tap must
          // fail soft instead of switching this tap to a different reference
          // domain and reintroducing a regular band pattern.
          visible += 1.0;
          continue;
        }
      } else {
        visible += 1.0;
        continue;
      }
    }
    float storedDepth = texture(
      u_pointShadow,
      vec4(texelRay, float(lightIndex))).r;

    visible += (receiverDepth > storedDepth + tapBiasDepth) ? 0.0 : 1.0;
  }

  return visible * (1.0 / 16.0);
}

// Reconstruct one exact integer depth pixel. Point-light normals use this
// explicit four-neighbour path instead of derivatives of depth-reconstructed
// positions: derivatives after divergent background/clear early-outs are not
// defined strongly enough at a model silhouette and were the source of the
// bright stair-step edge.
bool reconstructPointSceneViewPixel(ivec2 samplePix, out vec3 sceneView) {
  vec2 vpMin = ubo.u_viewport.xy;
  vec2 vpSize = max(ubo.u_viewport.zw, vec2(1.0));
  ivec2 depthExtent = textureSize(u_depth, 0).xy;
  if (any(lessThanEqual(depthExtent, ivec2(0))))
    return false;
  if (samplePix.x < int(vpMin.x) || samplePix.y < int(vpMin.y) ||
      float(samplePix.x) >= vpMin.x + vpSize.x ||
      float(samplePix.y) >= vpMin.y + vpSize.y ||
      any(lessThan(samplePix, ivec2(0))) ||
      any(greaterThanEqual(samplePix, depthExtent)))
    return false;

  float rawDepth = texelFetch(u_depth, samplePix, 0).r;
  if (!validFloat(rawDepth))
    return false;

  float minZ = ubo.u_viewportZ.x;
  float maxZ = ubo.u_viewportZ.y;
  float zLo = min(minZ, maxZ);
  float zHi = max(minZ, maxZ);
  if (rawDepth < zLo - 1.0e-5 || rawDepth > zHi + 1.0e-5)
    return false;
  // A0 is optional detail. If the projection's far endpoint is ambiguous,
  // disable it rather than interpreting clear pixels as blockers.
  if (ubo.u_depthContract.y <= 0.5)
    return false;
  float clearEpsilon = max(0.5 * ubo.u_depthContract.z, 1.0e-7);
  if (abs(rawDepth - ubo.u_depthContract.x) <= clearEpsilon)
    return false;

  float depthN = rawDepth;
  if (abs(maxZ - minZ) > 1.0e-6)
    depthN = (rawDepth - minZ) / (maxZ - minZ);
  depthN = clamp(depthN, 0.0, 1.0);

  vec2 uvVp = (vec2(samplePix) + vec2(WLC_PIXEL_CENTER) - vpMin) / vpSize;
  vec4 clip = vec4(uvVp.x * 2.0 - 1.0,
                   WLC_ROW0_IS_NDC_TOP ? 1.0 - uvVp.y * 2.0 : uvVp.y * 2.0 - 1.0,
                   depthN, 1.0);
  vec4 worldH = clip * ubo.u_invViewProj;
  if (!validVec4(worldH) || abs(worldH.w) < 1.0e-6)
    return false;

  vec4 sceneViewH = vec4(worldH.xyz / worldH.w, 1.0) * ubo.u_view;
  if (!validVec4(sceneViewH))
    return false;
  sceneView = sceneViewH.xyz;
  return validVec3(sceneView);
}

// Reconstruct the visible scene position at a viewport-relative UV. This uses
// the same integer-pixel/DXVK half-texel convention as the main receiver.
bool reconstructPointRaySceneView(vec2 uvVp, out vec3 sceneView) {
  if (!validFloat(uvVp.x) || !validFloat(uvVp.y) ||
      any(lessThanEqual(uvVp, vec2(0.0))) ||
      any(greaterThanEqual(uvVp, vec2(1.0))))
    return false;
  vec2 vpMin = ubo.u_viewport.xy;
  vec2 vpSize = max(ubo.u_viewport.zw, vec2(1.0));
  return reconstructPointSceneViewPixel(
      ivec2(vpMin + uvVp * vpSize), sceneView);
}

bool pointNeighbourTangent(vec3 centerView, ivec2 neighbourPixel,
                           float directionSign, float pixelFootprint,
                           out vec3 tangent, out float confidence) {
  tangent = vec3(0.0);
  confidence = 0.0;
  vec3 neighbourView;
  if (!reconstructPointSceneViewPixel(neighbourPixel, neighbourView))
    return false;

  vec3 delta = (neighbourView - centerView) * directionSign;
  float deltaLength = length(delta);
  float depthDelta = abs(abs(neighbourView.z) - abs(centerView.z));
  float depthGuard = max(pixelFootprint * 6.0,
                         abs(centerView.z) * 0.0015 + 0.5);
  float lengthGuard = max(pixelFootprint * 12.0,
                          abs(centerView.z) * 0.0030 + 1.0);
  if (!validVec3(delta) || !validFloat(deltaLength) ||
      !validFloat(depthDelta) || deltaLength <= 1.0e-5 ||
      depthDelta >= depthGuard || deltaLength >= lengthGuard)
    return false;

  float depthConfidence = 1.0 - smoothstep(
      depthGuard * 0.35, depthGuard, depthDelta);
  float lengthConfidence = 1.0 - smoothstep(
      lengthGuard * 0.45, lengthGuard, deltaLength);
  tangent = delta;
  confidence = clamp(min(depthConfidence, lengthConfidence), 0.0, 1.0);
  return confidence > 1.0e-4;
}

vec3 computePointLightViewNormal(vec3 centerView, out float confidence) {
  confidence = 0.0;
  float viewLength2 = dot(centerView, centerView);
  vec3 viewFacing = viewLength2 > 1.0e-10
      ? -centerView * inversesqrt(viewLength2)
      : vec3(0.0, 0.0, 1.0);

  vec2 vpSize = max(ubo.u_viewport.zw, vec2(1.0));
  vec4 centerClip = vec4(centerView, 1.0) * ubo.u_proj;
  float clipW = abs(centerClip.w);
  float projX = abs(ubo.u_proj[0][0]);
  float projY = abs(ubo.u_proj[1][1]);
  if (!validFloat(clipW) || !validFloat(projX) || !validFloat(projY) ||
      clipW <= 1.0e-6 || projX <= 1.0e-6 || projY <= 1.0e-6)
    return viewFacing;
  vec2 footprint = vec2(
      2.0 * clipW / (vpSize.x * projX),
      2.0 * clipW / (vpSize.y * projY));
  if (!validFloat(footprint.x) || !validFloat(footprint.y))
    return viewFacing;
  footprint = max(footprint, vec2(1.0e-4));

  ivec2 centerPixel = ivec2(gl_FragCoord.xy);
  vec3 dxLeft, dxRight, dyUp, dyDown;
  float cxLeft, cxRight, cyUp, cyDown;
  bool hasLeft = pointNeighbourTangent(
      centerView, centerPixel + ivec2(-1, 0), -1.0, footprint.x,
      dxLeft, cxLeft);
  bool hasRight = pointNeighbourTangent(
      centerView, centerPixel + ivec2(1, 0), 1.0, footprint.x,
      dxRight, cxRight);
  bool hasUp = pointNeighbourTangent(
      centerView, centerPixel + ivec2(0, -1), -1.0, footprint.y,
      dyUp, cyUp);
  bool hasDown = pointNeighbourTangent(
      centerView, centerPixel + ivec2(0, 1), 1.0, footprint.y,
      dyDown, cyDown);

  if ((!hasLeft && !hasRight) || (!hasUp && !hasDown))
    return viewFacing;
  vec3 dX = hasLeft && (!hasRight || cxLeft >= cxRight)
      ? dxLeft : dxRight;
  vec3 dY = hasUp && (!hasDown || cyUp >= cyDown)
      ? dyUp : dyDown;
  float confidenceX = hasLeft && (!hasRight || cxLeft >= cxRight)
      ? cxLeft : cxRight;
  float confidenceY = hasUp && (!hasDown || cyUp >= cyDown)
      ? cyUp : cyDown;

  vec3 normalRaw = cross(dY, dX);
  float normalLength2 = dot(normalRaw, normalRaw);
  if (!validFloat(normalLength2) || normalLength2 <= 1.0e-14)
    return viewFacing;
  vec3 reconstructed = normalRaw * inversesqrt(normalLength2);
  if (dot(reconstructed, viewFacing) < 0.0)
    reconstructed = -reconstructed;
  confidence = clamp(min(confidenceX, confidenceY), 0.0, 1.0);
  // viewFacing only resolves the hemisphere of a valid reconstructed normal.
  // It is never blended into point-light shading: doing so turns missing
  // neighbours at a thin silhouette into an artificial maximum-NdotV rim.
  return reconstructed;
}
