layout(std140,binding=1) uniform GltfMaterial {
    vec4 baseFactor, emissive, surface, alpha, subsurface;
    vec4 lightPosition[8], lightColor[8];
} material;
layout(binding=9) uniform texture2D baseColorMap;
#include "war3_cinematic_sampler.glsl"
// Both masked depth and forward shading apply the same UV, texture and material alpha.
// glTF base-color factors are linear; the sampled UNORM color needs the sRGB transfer.
vec4 surfaceColor(vec2 uv,vec4 vertexColor) {
    vec4 texel=texture(sampler2D(baseColorMap,linearSampler),uv);
    return vec4(cinemaLinear(texel.rgb),texel.a)*material.baseFactor*vertexColor;
}
