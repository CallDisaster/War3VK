#version 460
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
//
// 接收端的全屏三角形：不用顶点缓冲，画 3 个顶点。接收端按 gl_FragCoord 取像素，视口盖住整个视图即可。

void main() {
  vec2 corner = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
  gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
