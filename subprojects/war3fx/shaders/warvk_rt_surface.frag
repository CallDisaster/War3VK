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
#include "warvk_rt_legacy_environment.glsl"
// Auxiliary attachments are private to the direct-light variant.
layout(location=1) out vec4 surfacePosition;
layout(location=2) out vec4 surfaceNormals;
layout(location=3) out vec4 surfaceBase;
layout(location=4) out vec4 surfaceShading;
layout(location=5) out vec4 surfaceEmission;
layout(location=6) out vec4 surfaceTransmission;
#ifdef FILL_WITNESS
layout(location=7) out vec4 rasterFill;
#endif
vec2 octEncode(vec3 n){
    n/=max(1e-20,abs(n.x)+abs(n.y)+abs(n.z));
    return n.z>=0.0?n.xy:(1.0-abs(n.yx))*mix(vec2(-1),vec2(1),greaterThanEqual(n.xy,vec2(0)));
}
void main() {
#ifdef TRANSPORT_SURFACE
    vec2 dx=dFdx(uv),dy=dFdy(uv);
#endif
    vec4 base=surfaceColor(uv,color);
    vec3 geometric=cross(dFdx(world),dFdy(world));
    geometric=dot(geometric,geometric)>1e-15 ? normalize(geometric) : normalize(worldNormal);
    if(dot(geometric,worldNormal)<0.0)geometric=-geometric;
    if(material.alpha.y==1.0 && base.a<material.alpha.x) discard;
    vec3 N=normalize(worldNormal); if(!gl_FrontFacing && material.alpha.z>0.5) N=-N;
    vec3 macroNormal=N;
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
    vec3 beam=directBrdf(N,V,L,base.rgb,metal,rough)*sun;
    // The legacy colour is also the input for bloom on protected pixels.
    // Accumulate it in precisely the same order as the stock fragment.
    vec3 lit=beam,localLight=vec3(0);
    for(int i=0;i<int(material.alpha.w);i++) {
        vec3 toLight=material.lightPosition[i].xyz-world; float dist=max(1.0,length(toLight));
        float attenuation=pow(max(0.0,1.0-dist/material.lightPosition[i].w),2.0);
        vec3 point=directBrdf(N,V,toLight/dist,base.rgb,metal,rough)*material.lightColor[i].rgb*material.lightColor[i].w*attenuation;
        lit+=point;localLight+=point;
    }
    float ao=mix(1.0,texture(sampler2D(occlusionMap,linearSampler),uv).r,material.surface.w);
    vec3 ambient=ao*legacyEnvironment(world,N,V,base.rgb,metal,rough,sun);
    lit+=ambient;
    // Subtle grazing sunrise rim illumination when standing backlit against the rising sun!
    float rim=pow(1.0-max(0.0,dot(N,V)),3.2)*pow(max(0.0,dot(V,-L)),2.0)*(0.35+0.65*max(0.0,dot(N,normalize(L+vec3(0,0,0.45)))));
    lit+=ao*base.rgb*sun*rim*0.28;
    lit+=material.subsurface.rgb*material.subsurface.w*sun*max(0.0,-dot(N,L))*(.25+.75*pow(max(0.0,dot(V,-L)),3.0));
    vec3 emission=cinemaLinear(texture(sampler2D(emissiveMap,linearSampler),uv).rgb)*material.emissive.rgb;
    lit+=emission;
    outColor=vec4(cinemaSrgb(lit),base.a);
#ifdef TRANSPORT_SURFACE
    // Integrate the material normal over the raster footprint before normalizing.
    // Its lost length estimates slope variance unresolved at this pixel.
    vec3 mean=vec3(0);
    for(int j=0;j<2;++j)for(int i=0;i<2;++i){
        vec2 tap=uv+(.5*i-.25)*dx+(.5*j-.25)*dy;
        vec2 slope=(textureGrad(sampler2D(normalMap,linearSampler),tap,dx,dy).rg*2-1)*material.surface.z;
        mean+=.25*normalize(vec3(slope,sqrt(max(0,1-dot(slope,slope)))));
    }
    rough=pow(min(1,pow(rough,4)+2*max(0,1-length(mean))),.25);
    N=length(mean)>1e-5?normalize(mat3(T,B,macroNormal)*mean):macroNormal;
#endif
    surfacePosition=vec4(world,float(material.emissive.w>0)*(1.0+material.alpha.z));
    surfaceNormals=vec4(octEncode(geometric),octEncode(N));
    surfaceBase=vec4(base.rgb,metal);
    surfaceShading=vec4(N,rough);
#ifdef TRANSPORT_SURFACE
    // The transport already reads N from surfaceNormals. Keep the source
    // primitive ID beside roughness for coverage continuity across the pixel.
    surfaceShading.z=material.emissive.w;
#endif
    surfaceTransmission=vec4(material.subsurface.rgb*material.subsurface.w,ao);
    #ifdef FILL_WITNESS
    surfaceEmission=vec4(emission+localLight,base.a);
#else
    surfaceEmission=vec4(emission,base.a);
#endif
#ifdef FILL_WITNESS
    rasterFill=vec4(localLight+ambient+emission,base.a);
#endif
}
