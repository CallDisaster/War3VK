// Lengths and coefficients are in km and inverse km. Wavelengths are in nm.
#include "war3_sky_common.glsl"
#include "war3_cinematic_sampler.glsl"
#include "warvk_spectral_data.glsl"
#include "warvk_spectral_planet.glsl"
layout(std140,binding=3) uniform SpectralMedium {
    vec4 air;      // ozone DU, aerosol extinction at 550 nm, scale height, Angstrom exponent
    vec4 aerosol;  // single scattering albedo, phase g, stratospheric AOD, layer centre
    vec4 layer;    // layer sigma, ground altitude, ground albedo, spectral count
    vec4 camera;   // exposure factor, background aerosol at 550 nm, night floor cd/m2, Rayleigh scale
    vec4 profile;  // Rayleigh scale height, ozone peak and half width (km)
    vec4 sulfate;  // Angstrom exponent, single scattering albedo, phase g
} atm;
const float earth=spectralPlanetRadiusKm, ceiling=100.0;
float groundH(){return atm.layer.y;}
int bandCount(){return int(atm.layer.w);}
int groups(){return (bandCount()+3)/4;}
int waveIndex(int b){return min(40,b*(bandCount()==41?1:2));}
float gauss(float x,float m,float a,float b){float t=(x-m)/(x<m?a:b);return exp(-.5*t*t);}
vec3 xyzWeight(int b){
    if(b>=bandCount())return vec3(0);
    int i=waveIndex(b);float x=380+10*float(i);
    vec3 v=vec3(1.056*gauss(x,599.8,37.9,31.)+.362*gauss(x,442.,16.,26.7)-.065*gauss(x,501.1,20.4,26.2),
        .821*gauss(x,568.8,46.9,40.5)+.286*gauss(x,530.9,16.3,31.1),
        1.217*gauss(x,437.,11.8,36.)+.681*gauss(x,459.,26.,13.8));
    return v*(683.*solarSpectrum[i]*400./float(bandCount()-1)*((i==0||i==40)?.5:1.));
}
vec3 linearRGB(vec3 xyz){
    return max(vec3(0),vec3(dot(xyz,vec3(3.2406,-1.5372,-.4986)),
      dot(xyz,vec3(-.9689,1.8758,.0415)),dot(xyz,vec3(.0557,-.2040,1.0570))));
}
struct Bands {vec4 ray,ozone,trop,strat,bg;};
Bands coefficients(int group){
    Bands b;
    for(int j=0;j<4;++j){int i=waveIndex(4*group+j);float nm=380.+10.*i;
        b.ray[j]=.00124062/pow(nm*.001,4.)*atm.camera.w;
        b.ozone[j]=ozoneDU[i]*atm.air.x/atm.profile.z;
        b.trop[j]=atm.air.y*pow(nm/550.,-atm.air.w);
        b.strat[j]=atm.aerosol.z*pow(nm/550.,-atm.sulfate.x);
        b.bg[j]=atm.camera.y*pow(nm/550.,-1.3);
    }return b;
}
vec4 densities(float h){
    h=max(0.,h);float z=(h-atm.aerosol.w)/atm.layer.x;
    return vec4(exp(-h/atm.profile.x),max(0.,1.-abs(h-atm.profile.y)/atm.profile.z),exp(-h/atm.air.z),
                exp(-.5*z*z)*atm.sulfate.w);
}
vec4 extinction(Bands b,vec4 rho,float bg){
    return b.ray*rho.x+b.ozone*rho.y+b.trop*rho.z+b.strat*rho.w+b.bg*bg;
}
float discriminant(float h,float mu,float target){
    return ((earth+h)*mu)*((earth+h)*mu)+(target-h)*(2.*earth+target+h);
}
bool hitsGround(float h,float mu){return mu<0. && discriminant(h,mu,groundH())>=0.;}
float flight(float h,float mu){
    float rmu=(earth+h)*mu;
    if(hitsGround(h,mu))return max(0.,(-rmu-sqrt(max(0.,discriminant(h,mu,groundH())))));
    return -rmu+sqrt(max(0.,discriminant(h,mu,ceiling)));
}
float pathHeight(float h,float mu,float t){
    float r=earth+h,delta=t*(2.*r*mu+t);
    return h+delta/(sqrt(max(1.,r*r+delta))+r);
}
float solarMu(float h,float mus,float t,float cosTheta,float atHeight){
    return clamp(((earth+h)*mus+t*cosTheta)/(earth+atHeight),-1.,1.);
}
vec2 gridUv(float h,float mu,vec2 dims){
    vec2 q=vec2(clamp((mu+.25)/1.25,0.,1.),sqrt(clamp((h-groundH())/(ceiling-groundH()),0.,1.)));
    return (q*(dims-1.)+.5)/dims;
}
layout(binding=1) uniform texture2D pathColumns;
vec4 directT(Bands b,float h,float mu){
    if(hitsGround(h,mu))return vec4(0);
    vec2 uv=gridUv(h,mu,vec2(1024,128));uv.y*=.5;
    vec4 cols=textureLod(sampler2D(pathColumns,linearSampler),uv,0);
    float extra=atm.camera.y==0.?0.:textureLod(sampler2D(pathColumns,linearSampler),uv+vec2(0,.5),0).r;
    return exp(-extinction(b,cols,extra));
}
float cornette(float c,float g){
    return 3./(8.*skyPi)*(1.-g*g)*(1.+c*c)/((2.+g*g)*pow(max(.0001,1.+g*g-2.*g*c),1.5));
}
vec4 sourceScattering(Bands b,vec4 rho,float bg,float ct,bool phased){
    vec4 p=phased?vec4(3./(16.*skyPi)*(1.+ct*ct),cornette(ct,atm.aerosol.y),cornette(ct,atm.sulfate.z),cornette(ct,.75)):vec4(1);
    return b.ray*rho.x*p.x+b.trop*(rho.z*atm.aerosol.x*p.y)+b.strat*(rho.w*atm.sulfate.y*p.z)+b.bg*(bg*.95*p.w);
}
vec4 segment(vec4 extinction,float dt){
    vec4 a=extinction*dt;
    return mix((1.-exp(-a))/max(vec4(1e-20),extinction),dt*(1.-.5*a),lessThan(a,vec4(.001)));
}
