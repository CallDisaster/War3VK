#include "war3_cinematic_frame.glsl"
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 tangent;
layout(location=3) in vec2 uv0;
layout(location=4) in vec4 color0;
// Each row comes from one per-instance vertex attribute in D3DMATRIX memory order.
layout(location=5) in vec4 row0;
layout(location=6) in vec4 row1;
layout(location=7) in vec4 row2;
layout(location=8) in vec4 row3;
layout(location=9) in vec4 tintAndWind;
mat4 modelMatrix() {return transpose(mat4(row0,row1,row2,row3));}
