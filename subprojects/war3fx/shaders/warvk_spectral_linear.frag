#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require
#include "war3_cinematic_frame.glsl"
layout(binding=1) uniform texture2D extendedColour;
layout(location=0) out vec4 scene;
void main(){
    vec4 c=texelFetch(extendedColour,ivec2(gl_FragCoord.xy),0);
    // Extended sRGB in the game-compatible floating attachment is reversible above white.
    scene=vec4(min(cinemaLinear(c.rgb)*(1228.8/32768.),vec3(65504.)),c.a);
}
