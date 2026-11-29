#version 460
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
//
// 地表投射物遮罩（WarVK war3_shadow_caster_mask.frag）：投射物再画一遍到 R8 图，深度只测不写，
// 留下的是阴影图里最近的那个投射物是不是地表。只在接收端开着地表遮罩时需要。

#extension GL_EXT_scalar_block_layout : require
#extension GL_GOOGLE_include_directive : enable

#include "wlc_shadow_caster.glsl"

layout(location = 0) in vec2 v_uv;
layout(location = 0) out float o_casterMask;

void main() {
  // 1 = the nearest caster written to the depth map is S1 terrain.
  o_casterMask = ((p_flags & 0x10u) != 0u) ? 1.0 : 0.0;
}
