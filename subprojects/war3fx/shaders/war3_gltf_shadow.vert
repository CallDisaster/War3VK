#version 450
#extension GL_GOOGLE_include_directive : require
#include "war3_gltf_vertex.glsl"
layout(location=0) out vec2 uv;
layout(location=1) out vec4 color;
// Depth-only variant for the alpha-tested geometry prepass. The host's CSM
// replay uses the same pinned stream and world transform at each light matrix.
void main() {
    uv=uv0; color=color0;
    gl_Position=vec4(position,1)*modelMatrix()*cinema.viewProj;
}
