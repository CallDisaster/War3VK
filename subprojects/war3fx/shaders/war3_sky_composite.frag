#version 450
#extension GL_GOOGLE_include_directive : require
#include "war3_sky_common.glsl"
layout(binding=1) uniform texture2D sceneColor;
layout(binding=2) uniform texture2D sceneDepth;
layout(binding=4) uniform texture2D transmittance;
layout(binding=6) uniform texture2D skyView;
#include "war3_cinematic_sampler.glsl"
layout(location=0) out vec4 outColor;
void main() {
    ivec2 p=ivec2(gl_FragCoord.xy); float z=texelFetch(sampler2D(sceneDepth,linearSampler),p,0).r;
    vec3 d=viewRay(gl_FragCoord.xy);
    vec3 sky=texture(sampler2D(skyView,linearSampler),domeUv(d)).rgb;
    vec4 original=texelFetch(sampler2D(sceneColor,linearSampler),p,0);
    if(skyDepth(z)) {
        // Only the clear-depth branch paints a disc or star over the world.
        vec3 tr=texture(sampler2D(transmittance,linearSampler),opticalUv(observerHeight(),cinema.sun.z)).rgb;
        outColor=vec4(cinemaSrgb(sky+celestial(d,tr,1.0/max(cinema.viewport.z,cinema.viewport.w))),1);
    } else {
        // Preserve close foreground crispness while turning backlit sunrise crags & ridges into
        // moody atmospheric dark alpine silhouettes (like real mountaintop dawn photography!).
        vec3 world=unproject(gl_FragCoord.xy,canonicalDepth(z));
        float dist=distance(world,cinema.eyeTime.xyz);
        float h=max(0.0,(world.z-cinema.altitude.y)*cinema.altitude.z);
        float km=dist*cinema.altitude.z*cinema.aerial.x*exp(-h/cinema.aerial.y);
        vec3 ray,mie,ext; medium(observerHeight(),ray,mie,ext);
        vec3 horizonSky=texture(sampler2D(skyView,linearSampler),domeUv(normalize(vec3(d.xy,0.025)))).rgb;
        float lowSun=1.0-smoothstep(-0.02,0.22,max(0.0,cinema.sun.z));
        float sunUp=smoothstep(-0.08,0.02,cinema.sun.z);
        float dawnLow=lowSun*sunUp;
        float nightAmt=1.0-sunUp;
        vec3 linearCol=cinemaLinear(original.rgb);

        // Dark backlit alpine cliff silhouette harmonization against the low rising sun,
        // and cool moonlit indigo silhouette during Act I starlit night!
        float farMix=smoothstep(320.0,1500.0,dist);
        float sunFacing=smoothstep(-0.25,0.70,dot(d,cinema.sun.xyz));
        float luma=dot(linearCol,vec3(0.2126,0.7152,0.0722));
        vec3 dawnSil=mix(vec3(luma),linearCol,0.14)*mix(vec3(0.18,0.12,0.08),vec3(0.055,0.032,0.020),sunFacing);
        vec3 nightSil=mix(vec3(luma),linearCol,0.28)*vec3(0.12,0.18,0.34);
        vec3 harmonized=mix(linearCol,dawnSil,farMix*dawnLow*0.92);
        harmonized=mix(harmonized,nightSil,smoothstep(180.0,1400.0,dist)*nightAmt*0.72);

        // Moody warm dawn valley mist OR cool moonlit night mist!
        vec3 valleyMistFog=mix(mix(sky,horizonSky,0.55),
                               cinema.cloudShadow.rgb*1.45+horizonSky*vec3(0.34,0.25,0.15),
                               dawnLow*0.88);
        valleyMistFog=mix(valleyMistFog,sky*0.85+vec3(0.008,0.015,0.035),nightAmt*0.85);
        vec3 tr=exp(-km*(ext+vec3(0.10)*dawnLow+vec3(0.06)*nightAmt));
        outColor=vec4(cinemaSrgb(mix(valleyMistFog,harmonized,tr)),original.a);
    }
}
