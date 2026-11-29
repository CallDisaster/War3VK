// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
// 由 tests/port_shaders.py 从 WarVK 的 war3_shadow_receiver.frag 生成，不要手改。
// 与原文只差资源写法：DXVK 的全局采样器数组换成普通的组合图像采样器。
// 这是原文 main 的点光结尾（main 的最后一个花括号除外），由 wlc_receiver.frag 在 main 里包含。
// 去掉了原生模型光和屏幕空间接触光线两段（见 port_shaders.py 的 POINT_TAIL_CUTS）。

  if (!pointLightsEnabled) {
    o_color = vec4(baseColor + rimAdd, col.a);
    return;
  }

  uint lightCount = min(lights.u_count, 16u);

  vec3 accumLight = vec3(0.0);
  const float pointLightEnergyScale = 0.78;
  vec3 pointNormV = normV;
  bool pointNormalReady = false;
  float pointNormalConfidence = 0.0;

  for (uint i = 0; i < lightCount; i++) {
      float lRange = lights.u_lights[i].pos.w;
      vec3 lColor = lights.u_lights[i].color.rgb;
      float lIntensity = lights.u_lights[i].color.w;
      // Uniform across the frame and precomputed by the producer. The old
      // expression transformed the same world-space light once for every
      // full-resolution pixel and every active light.
      vec3 lPosV = lights.u_lights[i].params.yzw;

      vec3 L = lPosV - viewPos;
      float distSq = dot(L, L);
      // Most full-screen receiver pixels are outside a local light. Reject in
      // squared distance so those pixels do not pay a square root per light.
      // Positive/ordered comparisons retain the old fail-soft behavior for
      // negative or NaN producer data.
      if (lRange > 0.0 && distSq >= 0.0 &&
          distSq < lRange * lRange) {
          float dist = sqrt(max(distSq, 0.0));
          // War3 world units are large; raw inverse-square makes normal point
          // lights nearly invisible, then explodes into aliasing when boosted.
          // Use range-normalized falloff so light authoring remains predictable.
          float r = max(lRange, 1e-3);
          float x = clamp(dist / r, 0.0, 1.0);
          float window = max(1.0 - x * x, 0.0);
          window *= window; // smoothstep-like 收口
          float rangeFalloff = 1.0 / (1.0 + x * x * 6.0);
          float atten = window * rangeFalloff * lIntensity;

          vec3 Ldir = L / max(dist, 1e-6);
          if (!pointNormalReady) {
              pointNormV = computePointLightViewNormal(
                  viewPos, pointNormalConfidence);
              pointNormalReady = true;
          }
          // Point lights are direct emitters. Keep a strict Lambert terminator:
          // view-facing normal blends, half-Lambert wrap and a non-zero floor
          // illuminate back faces and make a local light look like ambient fill.
          float normalTrust = smoothstep(
              0.0, 0.35, clamp(pointNormalConfidence, 0.0, 1.0));
          float pointReceiverCosine = max(dot(pointNormV, Ldir), 0.0);
          float nFactor = pointReceiverCosine * normalTrust;
          if (nFactor <= 1.0e-4)
              continue;

          // u_view is an orthonormal world->view transform under the row-vector
          // convention used by this pass. Its transpose maps the reconstructed
          // view normal back to the cube map's world-space direction domain.
          vec3 pointNormW = pointNormV * transpose(mat3(ubo.u_view));

          float pointShadowFactor = 1.0;
          if (i < pointShadow.u_lightCount) {
              PointShadowLightData ps = pointShadow.u_lights[i];
              if (ps.enabled > 0.5) {
                  vec3 lightToFrag = worldPos - ps.lightPos.xyz;
                  float currentDist = length(lightToFrag);
                  float shadowRange = max(ps.lightPos.w, 1.0);
                  float shadowStrength = clamp(ps.shadowIntensity, 0.0, 1.0);

                  if (currentDist < shadowRange) {
                      // Fade the shadow term before the finite-radius light
                      // window reaches zero. This keeps the optional shadow
                      // from visibly snapping to fully lit at the range edge.
                      float rangeFadeStart =
                          clamp(pointShadow.u_filterParams.w, 0.50, 0.98);
                      // Use the cube's own distance/range domain. Today it is
                      // identical to the direct-light range, but keeping the
                      // transition local to the shadow contract prevents a
                      // stale/mismatched range from reintroducing a hard edge.
                      float shadowDistRatio =
                          clamp(currentDist / shadowRange, 0.0, 1.0);
                      float shadowRangeFade =
                          1.0 - smoothstep(rangeFadeStart, 1.0,
                                           shadowDistRatio);
                      if (shadowRangeFade > 1.0e-4) {
                          float visPoint = samplePointShadowPcf(
                              i, lightToFrag, currentDist, shadowRange,
                              ps.bias, pointNormW, normalTrust);
                          pointShadowFactor = mix(
                              1.0, visPoint,
                              shadowStrength * shadowRangeFade);
                      }
                  }
              }
          }

          float lightTerm = nFactor * atten * pointShadowFactor;
          accumLight += max(col.rgb, vec3(0.0)) * lColor *
                        (lightTerm * pointLightEnergyScale);
      }
  }

  // Keep light transport separated: the sun visibility only modulates the sun
  // base, while each point shadow only modulates its own direct contribution.
  vec3 finalColor = baseColor + accumLight + rimAdd;

  o_color = vec4(finalColor, col.a);
