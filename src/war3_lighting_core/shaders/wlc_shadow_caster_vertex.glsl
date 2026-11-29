// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
//
// 给编辑器自己的投射物顶点着色器包含。输出约定与 wlc_shadow_caster.frag 一致：
//   layout(location = 0) out vec2 v_uv;            // 漫反射贴图坐标（Alpha 测试用）
//   layout(location = 1) out vec3 v_surfaceCoord;  // 变换前的模型空间位置（哈希 Alpha 用，不要随帧变化）
#ifndef WLC_SHADOW_CASTER_VERTEX_GLSL
#define WLC_SHADOW_CASTER_VERTEX_GLSL

#include "wlc_shadow_caster.glsl"
#include "wlc_shadow_caster_bias.glsl"

// 世界位置（Z 向上）→ 本级联的裁剪坐标；地表投射物按 WarVK 往远处推 p_terrainDepthBias。
// 阴影图要用负高度视口来画（见 README“2b 绑定表”），与接收端的 uv.y 翻转对应。
vec4 wlcCasterClip(vec3 worldPos) {
  vec4 clipPos = vec4(worldPos, 1.0) * p_mvp;
  applyTerrainDepthBias(clipPos);
  return clipPos;
}

#endif
