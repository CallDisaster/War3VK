#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(binding=1) uniform texture2D material;
layout(location=0) out vec4 compact;
void main(){compact=texelFetch(material,ivec2(gl_FragCoord.xy),0);}
