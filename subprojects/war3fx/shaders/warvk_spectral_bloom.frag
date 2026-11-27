#version 460
#extension GL_GOOGLE_include_directive : require
#include "war3_cinematic_sampler.glsl"
layout(binding=1) uniform texture2D source;
layout(binding=2) uniform texture2D glare;
layout(std140,binding=3) uniform Bloom {vec4 params;};
layout(location=0) out vec4 colour;
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy);
    vec4 centre=texelFetch(sampler2D(source,linearSampler),p,0);
    vec2 uv=gl_FragCoord.xy/textureSize(sampler2D(source,linearSampler),0);
    vec3 scattered=texture(sampler2D(glare,linearSampler),uv).rgb;
    colour=vec4(mix(centre.rgb,scattered,clamp(params.x,0.,1.)),centre.a);
}
