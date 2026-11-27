#version 450
#extension GL_GOOGLE_include_directive : require
#include "war3_gltf_vertex.glsl"
layout(location=0) out vec3 world;
layout(location=1) out vec3 worldNormal;
layout(location=2) out vec4 worldTangent;
layout(location=3) out vec2 uv;
layout(location=4) out vec4 color;
void main() {
    mat4 model=modelMatrix(); world=(vec4(position,1)*model).xyz;
    // Non-uniform instance scales require an inverse-transpose for normals.
    // A mirrored transform also reverses the orientation of the tangent basis.
    mat3 linear=mat3(model);
    worldNormal=normalize(normal*transpose(inverse(linear)));
    worldTangent=vec4(normalize(tangent.xyz*linear),tangent.w*sign(determinant(linear)));
    uv=uv0; color=color0*vec4(tintAndWind.rgb,1);
    gl_Position=vec4(world,1)*cinema.viewProj;
}
