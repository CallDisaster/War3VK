#version 450
#extension GL_GOOGLE_include_directive : require
#include "war3_cinematic_frame.glsl"
layout(binding=1) uniform texture2D sceneColor;
layout(binding=2) uniform texture2D sceneDepth;
layout(binding=3) uniform texture2D clouds;
#include "war3_cinematic_sampler.glsl"
layout(location=0) out vec4 outColor;
void main() {
    ivec2 pixel=ivec2(gl_FragCoord.xy), size=textureSize(sampler2D(clouds,linearSampler),0);
    vec2 screen=vec2(textureSize(sampler2D(sceneColor,linearSampler),0));
    vec2 coord=(gl_FragCoord.xy/screen)*size-.5, f=fract(coord);
    float z=texelFetch(sampler2D(sceneDepth,linearSampler),pixel,0).r;
    vec4 sum=vec4(0); float weight=0.0;
    // Suppress low-resolution taps across depth discontinuities at terrain and mesh silhouettes.
    for(int y=0;y<2;y++) for(int x=0;x<2;x++) {
        ivec2 p=clamp(ivec2(floor(coord))+ivec2(x,y),ivec2(0),size-1);
        float nearZ=texelFetch(sampler2D(sceneDepth,linearSampler),ivec2((p+.5)*screen/vec2(size)),0).r;
        vec2 w=mix(1.0-f,f,vec2(x,y));
        float bilateral=w.x*w.y/(1.0+4000.0*abs(nearZ-z));
        weight+=bilateral; sum+=texelFetch(sampler2D(clouds,linearSampler),p,0)*bilateral;
    }
    // The raymarch stores integrated light in RGB and the remaining transmittance in A.
    vec4 light=sum/max(weight,1e-9), bg=texelFetch(sampler2D(sceneColor,linearSampler),pixel,0);
    outColor=vec4(cinemaSrgb(light.rgb+cinemaLinear(bg.rgb)*light.a),bg.a);
}
