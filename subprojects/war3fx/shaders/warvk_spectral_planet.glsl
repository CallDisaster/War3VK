#ifndef WARVK_SPECTRAL_PLANET
#define WARVK_SPECTRAL_PLANET
const float spectralPlanetRadiusKm=6371.;
float spectralHorizonMu(float heightKm,float boundaryKm){
    float h=max(heightKm-boundaryKm,0.);
    float r=spectralPlanetRadiusKm+boundaryKm;
    return -sqrt(h*(2.*r+h))/(r+h);
}
vec3 spectralBeam(vec4 sampleValue,float heightKm,float mu){
    return mu<spectralHorizonMu(heightKm,sampleValue.a)?vec3(0):sampleValue.rgb;
}
#endif
