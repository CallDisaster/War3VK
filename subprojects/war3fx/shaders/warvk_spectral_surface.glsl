#include "warvk_spectral_disc.glsl"
// Raster fallback and unowned materials. RT-owned pixels use the transport operator.
vec3 spectralSurface(vec3 world,vec3 n,vec3 v,vec3 base,float metal,float rough){
    vec3 tangent=normalize(cross(abs(n.z)<.99?vec3(0,0,1):vec3(1,0,0),n));
    vec3 bitangent=cross(n,tangent),irradiance=vec3(0);
    for(int i=0;i<12;++i){
        float u=(i+.5)/12.,phi=2.39996323*i;
        vec3 d=sqrt(u)*(cos(phi)*tangent+sin(phi)*bitangent)+sqrt(1.-u)*n;
        irradiance+=textureLod(sampler2D(skyView,linearSampler),domeUv(d),0).rgb/12.;
    }
    vec3 r=reflect(-v,n),mirror=textureLod(sampler2D(skyView,linearSampler),domeUv(r),0).rgb;
    if(rough<.06){
        float h=max(0.,cinema.altitude.x+(world.z-cinema.altitude.y)*cinema.altitude.z);
        vec3 beam=spectralBeam(textureLod(sampler2D(transmittance,linearSampler),opticalUv(h,r.z),0),h,r.z);
        mirror+=spectralCelestial(r,beam,1./max(cinema.viewport.z,cinema.viewport.w));
    }
    vec3 f=fresnel(mix(vec3(.04),base,metal),max(0.,dot(n,v)));
    return (1.-metal)*(1.-f)*base*irradiance+f*mix(mirror,irradiance,rough*rough);
}
