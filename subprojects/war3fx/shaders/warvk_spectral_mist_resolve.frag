#version 460
#extension GL_GOOGLE_include_directive : require
#include "war3_cinematic_frame.glsl"
#include "war3_cinematic_sampler.glsl"
#include "warvk_spectral_mist_uniform.glsl"
layout(binding=1) uniform texture2D scene;
layout(binding=2) uniform texture2D sceneDepth;
layout(binding=6) uniform texture3D integrated;
layout(location=0) out vec4 result;
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy);
    vec4 bg=texelFetch(sampler2D(scene,linearSampler),p,0);
    float z=texelFetch(sampler2D(sceneDepth,linearSampler),p,0).r;
    float dist=skyDepth(z)?mist.medium.w:distance(unproject(gl_FragCoord.xy,canonicalDepth(z)),cinema.eyeTime.xyz);
    float frac=sqrt(clamp(dist/mist.medium.w,0.,1.));
    vec2 uv=(gl_FragCoord.xy-cinema.viewport.xy-.5)/cinema.viewport.zw;
    float slices=float(textureSize(sampler3D(integrated,linearSampler),0).z);
    vec4 fog=texture(sampler3D(integrated,linearSampler),vec3(uv,(.5+frac*(slices-1.))/slices));
    result=vec4(cinemaSrgb(fog.rgb+fog.a*cinemaLinear(bg.rgb)),bg.a);
}
