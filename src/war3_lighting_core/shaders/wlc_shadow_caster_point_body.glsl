// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
// 由 tests/port_shaders.py 从 WarVK 的 war3_shadow_caster_point_frag.frag 生成，不要手改。
// 与原文只差资源写法：DXVK 的全局采样器数组换成普通的组合图像采样器。

float hash12(vec2 p) {
  return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

void main() {
  if ((p_flags & 0x4u) != 0u) {
    bool hashed = (p_flags & 0x8u) != 0u;
    float alpha = texture(
      u_alphaTex,
      v_uv).a;

    if (hashed) {
      float hashWidth = 0.06 + 0.05 * (1.0 - p_alphaRef);
      float delta = alpha - p_alphaRef;
      if (delta <= -hashWidth) {
        discard;
      } else if (delta < hashWidth) {
        float t = (delta + hashWidth) / (2.0 * hashWidth);
        ivec2 texSize = textureSize(
          u_alphaTex,
          0);
        vec2 texel = floor(fract(v_uv) * max(vec2(texSize), vec2(1.0)));
        vec2 hashP = texel + vec2(float(p_samplerIndex) * 17.0, 0.0);
        if (t < hash12(hashP))
          discard;
      }
    } else if (alpha < p_alphaRef) {
      discard;
    }
  }

  // Point shadows require radial cube depth. This shader is never used by
  // directional CSM, so gl_FragDepth is written on every surviving path.
  float faceDepth = 1.0 / max(gl_FragCoord.w, 1.0e-8);
  float resolution = max(float(p_pad0), 1.0);
  vec2 faceNdc = gl_FragCoord.xy * (2.0 / resolution) - vec2(1.0);
  float radialDepth = faceDepth * length(vec3(faceNdc, 1.0));
  float range = max(p_pointLightPosRange.w, 1.0);
  gl_FragDepth = clamp(radialDepth / range, 0.0, 1.0);
}
