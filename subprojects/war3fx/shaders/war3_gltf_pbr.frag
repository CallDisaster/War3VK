#version 450
#extension GL_GOOGLE_include_directive : require
#include "war3_sky_common.glsl"
#include "war3_gltf_material.glsl"
layout(binding=4) uniform texture2D transmittance;
layout(binding=6) uniform texture2D skyView;
layout(binding=10) uniform texture2D normalMap;
layout(binding=11) uniform texture2D metallicRoughness;
layout(binding=12) uniform texture2D occlusionMap;
layout(binding=13) uniform texture2D emissiveMap;
layout(location=0) in vec3 world;
layout(location=1) in vec3 worldNormal;
layout(location=2) in vec4 worldTangent;
layout(location=3) in vec2 uv;
layout(location=4) in vec4 color;
layout(location=0) out vec4 outColor;
vec3 fresnel(vec3 f0,float cosine) {return f0+(1.0-f0)*pow(1.0-cosine,5.0);}
// GGX with height-correlated Smith visibility. Fresnel removes reflected
// energy from the diffuse term. Perceptual roughness is squared for GGX alpha.
vec3 directBrdf(vec3 N,vec3 V,vec3 L,vec3 base,float metal,float rough) {
    vec3 H=normalize(V+L); float nv=max(.001,dot(N,V)), nl=max(.001,dot(N,L)), nh=max(0.0,dot(N,H));
    float a2=pow(rough,4.0),den=nh*nh*(a2-1.0)+1.0;
    float D=a2/(skyPi*den*den);
    float visibility=.5/max(.001,nl*sqrt(nv*nv*(1.0-a2)+a2)+nv*sqrt(nl*nl*(1.0-a2)+a2));
    vec3 F=fresnel(mix(vec3(.04),base,metal),clamp(dot(V,H),0.0,1.0));
    return max(dot(N,L),0.0)*((1.0-F)*(1.0-metal)*base/skyPi+D*visibility*F);
}
void main() {
    vec4 base=surfaceColor(uv,color);
    if(material.alpha.y==1.0 && base.a<material.alpha.x) discard;
    vec3 N=normalize(worldNormal); if(!gl_FrontFacing && material.alpha.z>0.5) N=-N;
    vec3 T=normalize(worldTangent.xyz-N*dot(N,worldTangent.xyz)), B=cross(N,T)*worldTangent.w;
    // Reconstruct Z after applying the artist's tangent-space normal strength.
    vec2 xy=(texture(sampler2D(normalMap,linearSampler),uv).rg*2.0-1.0)*material.surface.z;
    N=normalize(mat3(T,B,N)*vec3(xy,sqrt(max(0.0,1.0-dot(xy,xy)))));
    // The sky tables are read at level 0: the material sampler bound here is anisotropic, and the
    // seam of the dome lookup would smear along its row.
    vec3 V=normalize(cinema.eyeTime.xyz-world), L=cinema.sun.xyz;
    vec4 mr=texture(sampler2D(metallicRoughness,linearSampler),uv);
    float rough=clamp(mr.g*material.surface.y,.045,1.0),metal=mr.b*material.surface.x;
    float altitude=max(.05,cinema.altitude.x+(world.z-cinema.altitude.y)*cinema.altitude.z);
    vec3 sun=textureLod(sampler2D(transmittance,linearSampler),opticalUv(altitude,L.z),0.0).rgb*cinema.sunTint.rgb*cinema.sunTint.w;
    vec3 lit=directBrdf(N,V,L,base.rgb,metal,rough)*sun;
    for(int i=0;i<int(material.alpha.w);i++) {
        vec3 toLight=material.lightPosition[i].xyz-world; float dist=max(1.0,length(toLight));
        float attenuation=pow(max(0.0,1.0-dist/material.lightPosition[i].w),2.0);
        lit+=directBrdf(N,V,toLight/dist,base.rgb,metal,rough)*material.lightColor[i].rgb*material.lightColor[i].w*attenuation;
    }
    // Integrate a small cosine-weighted hemisphere for diffuse IBL. At summit
    // altitude, a bright cloud deck also reflects light onto the underside of
    // a sphere or leaf. Estimate its diffuse return before the cloud raymarch.
    vec3 zenith=textureLod(sampler2D(skyView,linearSampler),domeUv(vec3(0,0,1)),0).rgb;
    vec3 hemisphere=zenith*.25;
    for(int i=0;i<4;i++) {
        float az=float(i)*(.5*skyPi);
        vec3 incoming=vec3(.8660254*cos(az),.8660254*sin(az),.5);
        hemisphere+=.1875*textureLod(sampler2D(skyView,linearSampler),domeUv(incoming),0).rgb;
    }
    float aboveDeck=smoothstep(cinema.cloudLayer.x,cinema.cloudLayer.y,world.z);
    float deck=cinema.cloudPhase.w*aboveDeck*cinema.cloudLayer.z;
    float lowSun=1.0-smoothstep(0.0,0.24,max(0.0,L.z));
    // Warm alpenglow bounce rising off the sunlit sea of clouds onto summit stone & flower undersides!
    vec3 cloudGlowTint=mix(vec3(.92,.89,.86),mix(vec3(1.0,.52,.26),cinema.cloudTint.rgb,0.45),lowSun);
    vec3 bounce=deck*cinema.cloudShadow.w*(hemisphere+sun*max(0.06,L.z)*0.32)*cloudGlowTint;
    vec3 upper=textureLod(sampler2D(skyView,linearSampler),domeUv(normalize(N+vec3(0,0,.51))),0.0).rgb;
    // Richer cool-twilight sky dome fill + subtle twilight shadow floor so carved normal-map relief
    // stays crisp & readable on backlit granite monoliths and stone archways!
    vec3 twilightFill=mix(vec3(0.025,0.035,0.068),vec3(0.055,0.048,0.075),0.5+0.5*N.z);
    vec3 diffuse=mix(hemisphere,upper,.48)*1.55+twilightFill+bounce*(.60-.40*N.z);
    vec3 R=reflect(-V,N);
    vec3 mirror=textureLod(sampler2D(skyView,linearSampler),domeUv(R),0.0).rgb;
    // A mirror-smooth surface (still water) also shows the discs and the stars:
    // the sky-view LUT holds the sky's glow only.
    if(rough<0.06 && R.z>0.0) {
        vec3 discTr=textureLod(sampler2D(transmittance,linearSampler),opticalUv(observerHeight(),cinema.sun.z),0.0).rgb;
        mirror+=celestial(R,discTr,1.0/max(cinema.viewport.z,cinema.viewport.w));
    }
    mirror+=bounce*(1.0-smoothstep(-.18,.08,R.z));
    vec3 spec=mix(mirror,diffuse,rough*rough);
    vec3 F=fresnel(mix(vec3(.04),base.rgb,metal),max(0.0,dot(N,V)));
    float ao=mix(1.0,texture(sampler2D(occlusionMap,linearSampler),uv).r,material.surface.w);
    lit+=ao*(base.rgb*(1.0-metal)*(1.0-F)*diffuse+F*spec);
    // Subtle grazing sunrise rim illumination when standing backlit against the rising sun!
    float rim=pow(1.0-max(0.0,dot(N,V)),3.2)*pow(max(0.0,dot(V,-L)),2.0)*(0.35+0.65*max(0.0,dot(N,normalize(L+vec3(0,0,0.45)))));
    lit+=ao*base.rgb*sun*rim*0.28;
    lit+=material.subsurface.rgb*material.subsurface.w*sun*max(0.0,-dot(N,L))*(.25+.75*pow(max(0.0,dot(V,-L)),3.0));
    lit+=cinemaLinear(texture(sampler2D(emissiveMap,linearSampler),uv).rgb)*material.emissive.rgb;
    outColor=vec4(cinemaSrgb(lit),base.a);
}
