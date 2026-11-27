#include "warvk_spectral_planet.glsl"
float spectralObserverHeight(){
    return clamp(cinema.altitude.x+(cinema.eyeTime.z-cinema.altitude.y)*cinema.altitude.z,0.,100.);
}
// The common celestial function with a zero beam retains only the stock stars and moon.
vec3 spectralCelestial(vec3 d,vec3 beam,float width){
    float angle=acos(clamp(dot(d,cinema.sun.xyz),-1.,1.));
    float disc=1.-smoothstep(cinema.sun.w-width,cinema.sun.w+width,angle);
    float omega=4.*skyPi*pow(sin(.5*cinema.sun.w),2.);
    return celestial(d,vec3(0),width)+disc*beam*cinema.sunTint.w/omega;
}
