#version 450
#extension GL_GOOGLE_include_directive : require
#include "war3_cinematic_frame.glsl"
#include "war3_gltf_material.glsl"
layout(location=0) in vec2 uv;
layout(location=1) in vec4 color;
// Preserve holes in masked leaves during the camera-depth prepass. The cascade
// replay consumes the paired base texture, UV stream and material threshold.
void main() {
    if(material.alpha.y==1.0 && surfaceColor(uv,color).a<material.alpha.x) discard;
}
