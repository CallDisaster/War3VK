#ifndef WAR3_SKY_COMMON
#define WAR3_SKY_COMMON
#include "war3_cinematic_frame.glsl"
// Optical coefficients and path lengths are in inverse kilometres and kilometres.
const float skyPi=3.14159265359, groundRadius=6360.0, topRadius=6460.0;
const vec3 rayleighSea=vec3(0.005802,0.013558,0.033100);
const vec3 ozonePeak=vec3(0.000650,0.001881,0.000085);
float observerHeight() { return clamp(cinema.altitude.x+(cinema.eyeTime.z-cinema.altitude.y)*cinema.altitude.z,0.05,99.9); }
float boundary(float r,float mu,float radius,bool nearRoot) {
    float d=r*r*(mu*mu-1.0)+radius*radius;
    if(d<0.0) return -1.0;
    return -r*mu+(nearRoot?-1.0:1.0)*sqrt(d);
}
float pathLength(float r,float mu) {
    float ground=boundary(r,mu,groundRadius,true);
    return ground>0.0?ground:boundary(r,mu,topRadius,false);
}
void medium(float h,out vec3 ray,out vec3 mie,out vec3 extinction) {
    h=max(0.0,h);
    ray=rayleighSea*exp(-h/8.0)*cinema.atmosphere.x;
    float aerosol=exp(-h/1.2)*cinema.atmosphere.y;
    mie=vec3(0.003996*aerosol);
    extinction=ray+mie+0.00440*aerosol+ozonePeak*max(1.0-abs(h-25.0)/15.0,0.0)*cinema.atmosphere.w;
}
float hgPhase(float c,float g) {
    return (1.0-g*g)/(4.0*skyPi*pow(max(0.0001,1.0+g*g-2.0*g*c),1.5));
}
vec2 opticalUv(float h,float mu) {return vec2(0.5+0.5*mu,sqrt(clamp(h/100.0,0.0,1.0)));}
vec2 domeUv(vec3 dir) {return vec2(fract(atan(dir.y,dir.x)/(2.0*skyPi)+0.5),asin(clamp(dir.z,-1.0,1.0))/skyPi+0.5);}
vec3 domeDirection(vec2 uv) {
    float a=(uv.x-0.5)*2.0*skyPi, e=(uv.y-0.5)*skyPi;
    return vec3(cos(e)*cos(a),cos(e)*sin(a),sin(e));
}
float starHash(vec3 p) {
    p=fract(p*vec3(.1031,.11369,.13787)); p+=dot(p,p.yxz+19.19); return fract((p.x+p.y)*p.z);
}
// Project a spherical direction into a 3D lattice; adjacent cells are checked at their boundaries.
// Multi-magnitude jewel-like alpine stars + subtle sapphire-silver Milky Way band for Act I Mirror Lake!
vec3 starsAt(vec3 d,float footprint) {
    vec3 q=d*185.0, sum=vec3(0); vec3 cell=floor(q);
    float radius=max(0.072,footprint*185.0);
    for(int z=-1;z<=1;z++) for(int y=-1;y<=1;y++) for(int x=-1;x<=1;x++) {
        vec3 id=cell+vec3(x,y,z); float h=starHash(id);
        if(h<0.942) continue;
        float mag=pow((h-0.942)/0.058,2.2);
        vec3 center=id+vec3(starHash(id+4.0),starHash(id+9.0),starHash(id+16.0));
        float kelvin=mix(3200.0,12500.0,pow(starHash(id+21.0),1.35));
        vec3 wave=vec3(0.65,0.55,0.46);
        vec3 radiance=1.0/(pow(wave,vec3(5))*(exp(14387.77/(wave*kelvin))-1.0));
        vec3 temperature=radiance/max(radiance.r,max(radiance.g,radiance.b));
        float rStar=radius*(0.75+0.95*mag);
        float dist2=dot(q-center,q-center);
        sum+=temperature*exp(-dist2/(rStar*rStar))*(0.35+2.6*mag)*min(1.0,.028/(radius*radius));
    }
    // Natural atmospheric extinction fades faint stars out cleanly near the misty horizon!
    float horizonVis=smoothstep(0.025,0.16,d.z);
    // Delicate diagonal Milky Way star-cloud glow across the dark alpine zenith
    float galPlane=dot(d,normalize(vec3(.34,.72,.52)));
    float dustRift=0.55+0.45*sin(d.x*11.0+cos(d.y*13.0+d.z*9.0));
    float band=exp(-14.0*abs(galPlane))*(0.55+0.45*dustRift)*smoothstep(0.04,0.28,d.z);
    return sum*horizonVis+band*vec3(.009,.013,.024);
}
vec3 celestial(vec3 d,vec3 solarTrans,float width) {
    float sunAngle=acos(clamp(dot(d,cinema.sun.xyz),-1.0,1.0));
    float disc=1.0-smoothstep(cinema.sun.w-width,cinema.sun.w+width,sunAngle);
    float limb=sqrt(max(0.0,1.0-pow(min(1.0,sunAngle/max(cinema.sun.w,1e-5)),2.0)));
    // Blazing molten white-gold solar orb ringed by fiery crimson-orange low-sun corona (Photo 1!)
    float lowSun=1.0-smoothstep(-0.02,0.22,max(0.0,cinema.sun.z));
    float innerFlare=0.65*exp(-sunAngle/max(cinema.sun.w*2.2,0.0045));
    float midCorona=(0.18+0.14*lowSun)*exp(-sunAngle/max(cinema.sun.w*6.2,0.018));
    float outerAureole=(0.032+0.055*lowSun)*exp(-sunAngle/max(cinema.sun.w*16.0,0.075));
    vec3 baseSolar=solarTrans*cinema.sunTint.rgb*cinema.sunTint.w;
    float solarPeak=max(baseSolar.r,max(baseSolar.g,baseSolar.b));
    vec3 coreWhiteGold=mix(baseSolar,vec3(solarPeak)*vec3(1.0,0.96,0.78),0.72);
    // Fiery vermilion-scarlet diffraction halo hugging the molten gold disc at low sunrise!
    vec3 fieryRing=mix(baseSolar,vec3(solarPeak)*vec3(1.0,0.24,0.04),lowSun*0.85);
    vec3 outerWarm=mix(baseSolar,vec3(solarPeak)*vec3(1.0,0.48,0.12),lowSun*0.70);
    vec3 sunRaw=coreWhiteGold*(disc*(6.0+9.0*limb))+mix(coreWhiteGold,fieryRing,0.62)*innerFlare+fieryRing*midCorona+outerWarm*outerAureole;
    // Preserve blazing golden-white core + fiery crimson ring cleanly inside UNORM headroom!
    vec3 sun=sunRaw/(1.0+sunRaw*vec3(0.02,0.10,0.34));
    float dark=1.0-smoothstep(-.15,.025,cinema.sun.z);
    if(dark<.001) return sun;
    float angle=acos(clamp(dot(d,cinema.moon.xyz),-1.0,1.0)), r=cinema.moon.w;
    vec3 east=normalize(cross(abs(cinema.moon.z)>.99?vec3(1,0,0):vec3(0,0,1),cinema.moon.xyz));
    vec2 xy=vec2(dot(d,east),dot(d,cross(cinema.moon.xyz,east)))/r;
    vec3 n=vec3(xy,sqrt(max(0.0,1.0-dot(xy,xy))));
    float phase=(1.0-cinema.night.x)*skyPi;
    float maria=.78+.22*sin(8.0*xy.x+cos(12.0*xy.y))*cos(7.0*xy.y);
    float lunar=(1.0-smoothstep(r-width,r+width,angle))*max(.025,dot(n,vec3(sin(phase),0,cos(phase))))*maria;
    return sun+dark*(vec3(.78,.86,1.0)*cinema.night.y*cinema.night.w*(lunar*2.4+.12*exp(-angle/(3.2*r))+.025*exp(-angle/(10.0*r)))+starsAt(d,width)*cinema.night.z);
}
#endif
