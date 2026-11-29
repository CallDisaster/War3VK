#version 460
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
//
// 点光立方阴影的投射物片段着色器：立方图的每个投射物都用它（不透明的也用），把“到灯的径向距离 / 半径”写成深度。
// main 在 wlc_shadow_caster_point_body.glsl，由 tests/port_shaders.py 从 WarVK war3_shadow_caster_point_frag.frag 生成。
// 顶点着色器照用太阳投射物的那个：推常量的前 80 字节与 wlc_shadow_caster.glsl 相同，管线布局的推常量范围取 96 字节。

#extension GL_EXT_scalar_block_layout : require
#extension GL_GOOGLE_include_directive : enable

#include "wlc_shadow_caster_interface.h"

// 96 字节，由 wlc::PackPointCasterPush 填写（wlc::PointCasterPush）。
layout(push_constant, scalar, row_major)
uniform push_block {
  mat4 p_mvp;               // 这一面的 faceViewProj（D3D 行向量矩阵）
  uint p_flags;             // WAR3_SHADOW_CASTER_FLAG_ALPHA_TEST / _HASH_ALPHA / _POINT_SHADOW_LINEAR_DEPTH
  float p_alphaRef;         // Alpha 测试阈值 0..1（点光不加远级联偏移）
  float p_terrainDepthBias; // 恒为 0：深度由本着色器写
  uint p_pad0;              // 立方图每面的边长（WarVK 借用第一个填充位，名字照旧）
  vec4 p_pointLightPosRange; // xyz = 灯的位置，w = 半径
};
// WarVK 里这是 DXVK 的采样器编号，只给哈希 Alpha（默认关）的噪声作种子；核心取 0。
const uint p_samplerIndex = 0u;

layout(location = 0) in vec2 v_uv;

// 投射物的漫反射贴图，采样器与编辑器画这张贴图时相同；不带 Alpha 测试时绑任一 2D 图。
layout(set = 0, binding = 0) uniform sampler2D u_alphaTex;

#include "wlc_shadow_caster_point_body.glsl"
