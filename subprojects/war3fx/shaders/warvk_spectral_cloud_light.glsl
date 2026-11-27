#include "warvk_spectral_planet.glsl"
// White cloud droplets. Solar input is the same normal irradiance used by the set.
layout(std140,binding=1) uniform CloudLightingControl {vec4 cloudControl;};
layout(binding=10) uniform texture2D meanSky;
layout(binding=11) uniform texture3D airLight;
layout(binding=12) uniform texture3D airTransfer;
float sampleUpperBurningCloud(vec3 world,vec3 eye,bool withDetail,out float outH,out float outEdge);
// Two-stream quadrature. Sample the same density function and extinction used
// by the view march, along the path to either open face of this cloud.
vec2 diffuseTransmission(vec3 p,vec3 eye,bool upper,float height){
    float thickness=upper ? 1250. : max(1.,cinema.cloudLayer.y-cinema.cloudLayer.x);
    vec2 ds=thickness*vec2(1.-height,height)/4.;
    vec2 tau=vec2(0);
    for(int side=0;side<2;side++){
        for(int i=0;i<4;i++){
            vec3 q=p+vec3(0,0,(side==0?1.:-1.)*(float(i)+.5)*ds[side]);
            float h,edge;
            float rho=upper?sampleUpperBurningCloud(q,eye,false,h,edge):sampleLowerMistSea(q,eye,false,h,edge);
            tau[side]+=rho*ds[side];
        }
    }
    return exp(-sqrt(3.)*tau*(upper?.0155:.0098));
}
vec3 cloudSource(vec3 pos,vec3 d,float opticalDepth,float oldAmbient,vec3 eye,bool upper,float height){
    vec3 location=vec3(pos.xy*cinema.altitude.z,6371.+cinema.altitude.x+(pos.z-cinema.altitude.y)*cinema.altitude.z);
    float h=length(location)-6371.,mu=dot(normalize(location),cinema.sun.xyz);
    vec3 beam=spectralBeam(textureLod(sampler2D(transmittance,linearSampler),opticalUv(h,mu),0),h,mu)*cinema.sunTint.w;
    float c=dot(d,cinema.sun.xyz);
    float phase=.9*hgPhase(c,cinema.cloudPhase.x)+.1*hgPhase(c,cinema.cloudPhase.y);
    vec3 above=texelFetch(sampler2D(meanSky,linearSampler),ivec2(0,0),0).rgb;
    vec3 below=texelFetch(sampler2D(meanSky,linearSampler),ivec2(1,0),0).rgb;
    bool previous=cloudControl.x==1. || cloudControl.x==3.;
    vec2 tr=previous ? vec2(oldAmbient) : diffuseTransmission(pos,eye,upper,clamp(height,0.,1.));
    if(cloudControl.x>=2.)beam=vec3(0);
    return beam*(exp(-opticalDepth)*phase)+above*tr.x+below*tr.y;
}
vec3 airAtCloud(vec3 light,vec3 d,float distanceWorld){
    float km=distanceWorld*cinema.altitude.z;
    vec3 uv=vec3(domeUv(d),(clamp(log2(1.+km)/7.,0.,1.)*15.+.5)/16.);
    return textureLod(sampler3D(airLight,linearSampler),uv,0).rgb
        +textureLod(sampler3D(airTransfer,linearSampler),uv,0).rgb*light;
}
