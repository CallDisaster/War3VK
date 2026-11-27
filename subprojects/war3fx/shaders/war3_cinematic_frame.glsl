#ifndef WAR3_CINEMATIC_FRAME
#define WAR3_CINEMATIC_FRAME
#ifndef CINEMA_FRAME_BINDING
#define CINEMA_FRAME_BINDING 0
#endif
layout(std140, row_major, set=0, binding=CINEMA_FRAME_BINDING) uniform CinemaFrame {
    mat4 viewProj, invViewProj, previousViewProj;
    vec4 eyeTime, viewport, depthRange;
    vec4 sun, sunTint, moon, night;
    vec4 atmosphere, altitude, aerial;
    vec4 cloudLayer, cloudWind, cloudTint, cloudShadow, cloudPhase, cloudQuality, valley, cirrus;
    vec4 grade, film, lift, gamma, gain;
} cinema;

vec2 cinemaNdc(vec2 pixel) {
    // D3D9 raster centers and the host's negative-height world viewport.
    return ((pixel - cinema.viewport.xy - 0.5) / cinema.viewport.zw * 2.0 - 1.0) * vec2(1,-1);
}
vec3 unproject(vec2 pixel, float z) {
    vec4 h = vec4(cinemaNdc(pixel), z, 1) * cinema.invViewProj;
    return h.xyz / (abs(h.w) < 1e-9 ? (h.w < 0.0 ? -1e-9 : 1e-9) : h.w);
}
float canonicalDepth(float z) { return clamp((z-cinema.depthRange.x)*cinema.depthRange.y,0.0,1.0); }
bool skyDepth(float z) {
    float d = canonicalDepth(z);
    return (cinema.depthRange.w > 0.0 ? d : 1.0-d) >= cinema.aerial.w;
}
vec3 viewRay(vec2 pixel) {
    float a=cinema.depthRange.w>0.0?0.25:0.75;
    return normalize(unproject(pixel,1.0-a)-unproject(pixel,a));
}
vec3 cinemaLinear(vec3 c) { return mix(c/12.92,pow((max(c,0.0)+0.055)/1.055,vec3(2.4)),greaterThan(c,vec3(0.04045))); }
vec3 cinemaSrgb(vec3 c) {
    c=max(c,vec3(0)); return mix(12.92*c,1.055*pow(c,vec3(1.0/2.4))-0.055,greaterThan(c,vec3(0.0031308)));
}
#endif
