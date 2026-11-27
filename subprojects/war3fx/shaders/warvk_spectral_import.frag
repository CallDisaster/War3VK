#version 460
#extension GL_EXT_samplerless_texture_functions : require
layout(binding=1) uniform texture2D nativeColour;
layout(location=0) out vec4 colour;
void main(){colour=texelFetch(nativeColour,ivec2(gl_FragCoord.xy),0);}
