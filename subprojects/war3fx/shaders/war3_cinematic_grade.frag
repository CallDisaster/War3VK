#version 450
#extension GL_GOOGLE_include_directive : require
#include "war3_cinematic_frame.glsl"
layout(binding=1) uniform texture2D sceneColor;
#include "war3_cinematic_sampler.glsl"
layout(location=0) out vec4 outColor;
// AgX base contrast polynomial in its log2 encoding, linear Rec.709 input/output.
vec3 agx(vec3 x) {
    const mat3 inset=mat3(.842479,.078434,.079223,.042328,.878469,.079166,.042375,.078434,.879143);
    vec3 t=clamp((log2(max(inset*x,vec3(1e-8)))+12.47393)/16.5,0.0,1.0);
    vec3 t2=t*t,t4=t2*t2;
    vec3 sigmoid=15.5*t4*t2-40.14*t4*t+31.96*t4-6.868*t2*t+.4298*t2+.1191*t-.00232;
    return pow(max(inverse(inset)*sigmoid,0.0),vec3(2.2));
}
// Decode the host's display-encoded color before exposure, film response and
// lift/gamma/gain. Apply the framing matte after color adjustment for clean black bars.
void main() {
    ivec2 p=ivec2(gl_FragCoord.xy);
    vec2 size=vec2(textureSize(sampler2D(sceneColor,linearSampler),0)), uv=gl_FragCoord.xy/size;
    vec4 scene=texelFetch(sampler2D(sceneColor,linearSampler),p,0);
    vec3 c=cinemaLinear(scene.rgb)*exp2(cinema.grade.x);
    if(cinema.film.y==1.0) c=(c*(2.51*c+.03))/(c*(2.43*c+.59)+.14);
    // Normalize AgX against near-white display headroom so sunlit highlights & solar disc stay luminous!
    if(cinema.film.y==2.0) c=agx(c*1.28)/max(agx(vec3(1.45)),vec3(1e-4));
    c=pow(max(c+cinema.lift.rgb,0.0),1.0/max(cinema.gamma.rgb,vec3(.01)))*cinema.gain.rgb;
    c=mix(vec3(dot(c,vec3(.2126,.7152,.0722))),c,cinema.grade.y);
    c=(c-.18)*cinema.grade.z+.18;
    c*=1.0-cinema.grade.w*smoothstep(.15,.70,length(uv-.5));
    float aspect=size.x/size.y, box=cinema.film.x;
    if(box>0.0 && (abs(uv.y-.5)>.5*aspect/box || abs(uv.x-.5)>.5*box/aspect)) c=vec3(0);
    outColor=vec4(cinemaSrgb(c),scene.a);
}
