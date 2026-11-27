#version 460
#extension GL_GOOGLE_include_directive : require
#include "war3_sky_common.glsl"
#include "warvk_spectral_disc.glsl"
#include "war3_cinematic_sampler.glsl"
layout(binding=1) uniform texture2D scene;
layout(binding=2) uniform texture2D depthMap;
layout(binding=4) uniform texture2D solarBeam;
layout(binding=6) uniform texture2D skyView;
layout(binding=10) uniform texture3D airLight;
layout(binding=11) uniform texture3D airTransfer;
layout(location=0) out vec4 outColor;
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy);
    vec4 original=texelFetch(sampler2D(scene,linearSampler),p,0);
    float z=texelFetch(sampler2D(depthMap,linearSampler),p,0).r;
    vec3 d=viewRay(gl_FragCoord.xy);vec2 uv=domeUv(d);
    if(skyDepth(z)){
        vec3 sky=texture(sampler2D(skyView,linearSampler),uv).rgb;
        float h=spectralObserverHeight();
        vec3 beam=spectralBeam(texture(sampler2D(solarBeam,linearSampler),opticalUv(h,d.z)),h,d.z);
        outColor=vec4(cinemaSrgb(sky+spectralCelestial(d,beam,1./max(cinema.viewport.z,cinema.viewport.w))),1);
    }else{
        vec3 world=unproject(gl_FragCoord.xy,canonicalDepth(z));
        float km=distance(world,cinema.eyeTime.xyz)*cinema.altitude.z;
        vec3 at=vec3(uv,(clamp(log2(1.+km)/7.,0.,1.)*15.+.5)/16.);
        vec3 ins=texture(sampler3D(airLight,linearSampler),at).rgb;
        vec3 tr=texture(sampler3D(airTransfer,linearSampler),at).rgb;
        outColor=vec4(cinemaSrgb(ins+tr*cinemaLinear(original.rgb)),original.a);
    }
}
