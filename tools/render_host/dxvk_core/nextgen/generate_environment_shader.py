"""Compile the stock atmosphere and clouds for a direction at the lighting reference."""
from pathlib import Path
import sys


def replace_once(source, original, replacement):
    if source.count(original) != 1:
        raise ValueError("stock shader contract changed: " + original)
    return source.replace(original, replacement)


if sys.argv[1]=="aerial":
    source,output,depfile=map(Path,sys.argv[2:])
    shader=source.read_text(encoding="utf-8")
    shader=replace_once(shader,"layout(location=0) out vec4 outColor;", """layout(binding=7) uniform texture2D ownership;
layout(std140,binding=3) uniform TransportLook {vec4 strength;};
layout(location=0) out vec4 outColor;""")
    shader=replace_once(shader,"vec3 tr=exp(-km*", """if(texelFetch(sampler2D(ownership,linearSampler),p,0).w>0){
            harmonized=mix(linearCol,harmonized,strength.x);
            valleyMistFog=mix(mix(sky,horizonSky,.55),valleyMistFog,strength.x);
        }
        vec3 tr=exp(-km*""")
    output.write_text(shader,encoding="utf-8")
    depfile.write_text(output.as_posix()+": "+source.as_posix().replace(" ",chr(92)+" ")+"\n",encoding="utf-8")
    sys.exit(0)

cloud_path, common_path, output, depfile = map(Path, sys.argv[1:])
cloud = cloud_path.read_text(encoding="utf-8")
common = common_path.read_text(encoding="utf-8")
# The ray-traced disc already supplies the core. The drawn atmosphere still
# contains its corona, airlight and the night sky.
common = replace_once(common, "float disc=1.0-smoothstep(cinema.sun.w-width,cinema.sun.w+width,sunAngle);",
                      "float disc=0.0;")
cloud = replace_once(cloud, '#include "war3_sky_common.glsl"', common)
start = cloud.index("    vec2 depthSz =", cloud.index("void main()"))
end = cloud.index("    vec3 skyAlongRay", start)
cloud = cloud[:start] + """    vec3 eye = cinema.eyeTime.xyz;
    float az=(uv.x-.5)*2.0*skyPi,z=2.0*uv.y-1.0;
    vec3 d=vec3(sqrt(max(0.0,1.0-z*z))*vec2(cos(az),sin(az)),z);
    const bool isSky = true;
    const float tMax = 68000.0;
""" + cloud[end:]
start = cloud.index("    float jitter =", cloud.index("void main()"))
end = cloud.index("    vec3 scatter", start)
cloud = cloud[:start] + """    const float jitter = 0.5;
    vec3 solarTr=textureLod(sampler2D(transmittance,linearSampler),opticalUv(observerHeight(),cinema.sun.z),0).rgb;
    vec3 background=skyAlongRay+celestial(d,solarTr,1.0/1902.0);
    if(cinema.cloudPhase.w==0.0){
        imageStore(cloudLight,p,vec4(background,1));
        return;
    }
""" + cloud[end:]
# Shafts use the viewer's depth along a projected screen segment. They are a
# view effect and have no direction-only transport definition.
cloud = replace_once(cloud, "scatter += computeCrepuscularGodRays(uv, eye, d, jitter);", "")
cloud = replace_once(cloud, "imageStore(cloudLight, p, vec4(scatter, tr));",
                     "imageStore(cloudLight, p, vec4(scatter + tr * background, tr));")
# Only colour is consumed. Drop the auxiliary distance image and its single write.
cloud = "\n".join(line for line in cloud.splitlines()
                  if "imageStore(sampleDistance," not in line and "uniform image2D sampleDistance;" not in line)
output.write_text(cloud + "\n",encoding="utf-8")
# Ninja accepts forward slashes; spaces in dependencies must be escaped.
def dep(path):
    return path.as_posix().replace(" ", "\\ ")
depfile.write_text(dep(output) + ": " + dep(cloud_path) + " " + dep(common_path) + "\n", encoding="utf-8")
