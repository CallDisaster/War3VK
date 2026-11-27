#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(binding=1) uniform texture2D positionMask;
layout(binding=2) uniform texture2D litColor;
#ifdef LINEAR_LIGHT
layout(std140,binding=0) uniform Display {vec4 settings;};
vec3 encode(vec3 c){return mix(12.92*c,1.055*pow(max(c,vec3(0)),vec3(1.0/2.4))-.055,greaterThan(c,vec3(.0031308)));}
#endif
layout(location=0) out vec4 outColor;
void main(){
  ivec2 p=ivec2(gl_FragCoord.xy);
  float owner=texelFetch(positionMask,p,0).w;
#ifdef PRESERVE_LEGACY
  if(owner>0.0)discard;
#else
  if(owner<=0.0)discard;
#endif
  outColor=texelFetch(litColor,p,0);
#ifdef LINEAR_LIGHT
  // Keep the midtones linear; a common scale preserves hue in the BGRA bridge.
  float peak=max(max(outColor.r,outColor.g),outColor.b);
  float start=1.0-clamp(settings.x,0.0,1.0)*.4;
  if(peak>start && start<1.0){
    float excess=(peak-start)/(1.0-start);
    outColor.rgb*= (start+(1.0-start)*excess/(1.0+excess))/peak;
  }
  outColor.rgb=encode(outColor.rgb);
#endif
}
