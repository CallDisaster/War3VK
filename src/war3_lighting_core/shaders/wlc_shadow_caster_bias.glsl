// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
// 由 tests/port_shaders.py 从 WarVK 的 war3_shadow_caster_vert.vert 生成，不要手改。
// 与原文只差资源写法：DXVK 的全局采样器数组换成普通的组合图像采样器。

void applyTerrainDepthBias(inout vec4 clipPos) {
  if ((p_flags & WAR3_SHADOW_CASTER_FLAG_STAGE1_TERRAIN) != 0u && p_terrainDepthBias > 0.0 && clipPos.w > 0.0) {
    // No clamp here: clamping one vertex of a large triangle would tilt the
    // depth across it. The pipeline clamps depth per fragment.
    clipPos.z += p_terrainDepthBias * clipPos.w;
  }
}
