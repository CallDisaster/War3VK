"""Retain production cloud density, integration bounds and water waves in opt-in variants."""
import sys
from pathlib import Path

def section(src, start, end, new):
    a=src.index(start)
    return src[:a]+new+src[src.index(end,a):]

def once(src, old, new):
    if src.count(old)!=1:
        raise ValueError("shader source contract changed: "+old)
    return src.replace(old,new)

def cloud(src, panorama):
    marker="vec3 computeLowerMistLighting"
    src=once(src,marker,'#include "warvk_spectral_cloud_light.glsl"\n'+marker)
    src=section(src,"    float cosTheta = dot(cinema.sun.xyz, d);","\n}", 
                "    return cloudSource(p,d,tauSun,cavityAo,eye,false,h);")
    src=section(src,"    // High-contrast photographic","    const int steps = 64;","")
    src=once(src,"normalize(vec3(cinema.sun.xy, min(cinema.sun.z, -0.025)))","cinema.sun.xyz")
    src=section(src,"            // Thick interior","            float sigma = rho * 0.0155;",
                "            vec3 lit=airAtCloud(cloudSource(pos,d,tauSun,exp(-rho),eye,true,h),d,t);\n")
    src=section(src,"                // Smooth aerial perspective","                float weight = tr",
                "                lit=airAtCloud(lit,d,sampleT);\n")
    src=once(src,"    scatter += computeCrepuscularGodRays(uv, eye, d, jitter);","")
    if panorama:
        prefix,main,src=src.partition("void main()")
        if not main:raise ValueError("cloud entry point missing")
        src=section(src,"    vec2 depthSz =","    vec3 skyAlongRay", """    vec3 eye=cinema.eyeTime.xyz;
    float az=(uv.x-.5)*2.*skyPi,z=2.*uv.y-1.;
    vec3 d=vec3(sqrt(max(0.,1.-z*z))*vec2(cos(az),sin(az)),z);
    const bool isSky=true;
    const float tMax=68000.;
""")
        src=section(src,"    float jitter =","    vec3 scatter","""    const float jitter=.5;
    vec3 background=skyAlongRay+celestial(d,vec3(0),1./1902.);
    if(cinema.cloudPhase.w==0.){imageStore(cloudLight,p,vec4(background,1));return;}
""")
        src=once(src,"vec4(scatter, tr)","vec4(scatter+tr*background,tr)")
        src="\n".join(l for l in (prefix+main+src).splitlines() if "imageStore(sampleDistance," not in l and "uniform image2D sampleDistance;" not in l)
    return src

def water(src):
    src=once(src,"vec3 Lglint = glintLightDir(V);","vec3 Lglint=cinema.sun.xyz;")
    src=once(src,'#include "war3_sky_common.glsl"', '#include "war3_sky_common.glsl"\n#include "warvk_spectral_disc.glsl"')
    src=once(src,"vec3 directLight = sunlight * smoothstep(SunRise.x, SunRise.y, water.toSun.z);",
             """float waterHeight=cinema.altitude.x+(waterPosition.z-cinema.altitude.y)*cinema.altitude.z;
    vec3 directLight=spectralBeam(textureLod(SNAP(cinematicTransmittance),
        opticalUv(waterHeight,cinema.sun.z),0),waterHeight,cinema.sun.z)*cinema.sunTint.w;""")
    src=once(src,"vec3 glintTint = mix(directLight, mix(directLight, vec3(1.0, 0.98, 0.94), 0.45), clamp(shaped, 0.0, 1.0));","vec3 glintTint=directLight;")
    src=once(src,"textureLod(SNAP(cinematicTransmittance), opticalUv(observerHeight(),cinema.sun.z),0).rgb",
        "spectralBeam(textureLod(SNAP(cinematicTransmittance),opticalUv(waterHeight,Rsky.z),0),waterHeight,Rsky.z)")
    src=once(src,"+ celestial(Rsky", "+ spectralCelestial(Rsky")
    src=once(src,"color = clamp(color, 0.0, 1.0);","color.a=clamp(color.a,0.,1.);")
    src=once(src,"vec4 game = out_Color0;","vec4 game=vec4(cinemaLinear(out_Color0.rgb),out_Color0.a);")
    for coord in ("tap","pixel","hitTap"):
        raw=f"texelFetch(SNAP(waterSceneColor), {coord}, 0).rgb"
        src=once(src,raw,"cinemaLinear("+raw+")")
    src=once(src,"sky = cinemaSrgb(textureLod(SNAP(cinematicDome),domeUv(Rsky),0).rgb",
                 "sky = (textureLod(SNAP(cinematicDome),domeUv(Rsky),0).rgb")
    src=once(src,"vec3 sky = waterSky(Rsky, water.toSun.z, sunlight, Lglint);",
                 "vec3 sky=cinemaLinear(waterSky(Rsky,water.toSun.z,sunlight,Lglint));")
    src=once(src,"clamp(water.ambient.rgb * 0.68 + directLight * 0.52, vec3(0.06), vec3(1.25))",
                 "water.ambient.rgb*.68+directLight*.52")
    src=once(src,"clamp(water.ambient.rgb * 0.56 + directLight * 0.68, vec3(0.10), vec3(1.15))",
                 "(water.ambient.rgb*.56+directLight*.68)")
    # The in-place pipeline blends ONE / ONE_MINUS_SRC_ALPHA on extended sRGB.
    # Solve for its premultiplied RGB so the resulting pixel is the linear composite.
    return once(src,"out_Color0 = base;", """vec3 behind=texelFetch(SNAP(waterSceneColor),ivec2(gl_FragCoord.xy),0).rgb;
    vec3 combined=base.rgb+(1.-base.a)*cinemaLinear(behind);
    out_Color0=vec4(cinemaSrgb(combined)-(1.-base.a)*behind,base.a);""")

def surface(src,mrt):
    src=once(src,"float altitude=max(.05,","float altitude=max(0.,")
    src=once(src,"textureLod(sampler2D(transmittance,linearSampler),opticalUv(altitude,L.z),0.0).rgb",
        "spectralBeam(textureLod(sampler2D(transmittance,linearSampler),opticalUv(altitude,L.z),0),altitude,L.z)")
    if mrt:
        src=once(src,'#include "warvk_rt_legacy_environment.glsl"', '#include "warvk_spectral_surface.glsl"')
        return once(src,"legacyEnvironment(world,N,V,base.rgb,metal,rough,sun)","spectralSurface(world,N,V,base.rgb,metal,rough)")
    src=once(src,"void main()", '#include "warvk_spectral_surface.glsl"\nvoid main()')
    src=section(src,"    // Integrate a small","    float ao=", "")
    return once(src,"lit+=ao*(base.rgb*(1.0-metal)*(1.0-F)*diffuse+F*spec);","lit+=ao*spectralSurface(world,N,V,base.rgb,metal,rough);")

if __name__=="__main__":
    mode,source,dest,depfile=sys.argv[1:]
    dependencies=[source]
    src=Path(source).read_text(encoding="utf-8")
    if mode=="disc":
        transport=Path(source).with_name("warvk_rt_transport.glsl")
        dependencies.append(transport)
        secondary=once(transport.read_text(encoding="utf-8"),
            "float limb=-sqrt(height*(12720+height))/(6360+height);",
            "float limb=spectralHorizonMu(height,texelFetch(skyTables[0],ivec2(0),0).a);")
        src=once(src,'#include "warvk_rt_transport.glsl"',secondary)
        src=once(src,"const float pi=",'#include "warvk_spectral_planet.glsl"\nconst float pi=')
        variant=section(src,"  const float radiusKm=6360;","  float r=tan(disc.w);",
            "  float limb=spectralHorizonMu(height,texelFetch(skyTables[0],ivec2(0),0).a);\n")
        if variant.count("clamp(height,.05,100)")!=2:raise ValueError("disc altitude contract changed")
        variant=variant.replace("clamp(height,.05,100)","clamp(height,0.,100)")
    elif mode=="night_glare":
        variant=once(src,"layout(rgba16f,binding=8)","layout(rgba32f,binding=8)")
    elif mode in ("night_multiple","night_view","night_aerial"):
        header='#include "warvk_spectral.glsl"'
        variant=once(src,header,header+'\n#include "warvk_catalog_multiple_grid.glsl"')
        variant=once(variant,"directT(b,z,ms)","catalogIncidentBeam(b,z,ms,false)")
        if mode=="night_multiple":
            variant=once(variant,"mix(-.25,1.,float(p.x)/63.)","catalogSolarMu(p.x)")
            variant=once(variant,"directT(b,groundH(),ms)*max(ms,0.)","catalogIncidentBeam(b,groundH(),ms,true)")
        else:
            variant=once(variant,"gridUv(z,ms,vec2(64,32))","catalogMultipleUv(z,ms)")
            if mode=="night_view":
                variant=once(variant,"gridUv(groundH(),ms,vec2(64,32))","catalogMultipleUv(groundH(),ms)")
                variant=once(variant,"directT(b,groundH(),ms)*(max(0.,ms)/skyPi)","catalogIncidentBeam(b,groundH(),ms,true)/skyPi")
    elif mode in ("grade","catalog_grade"):
        variant=once(src,"void main()", "layout(binding=2) uniform texture2D exposureMeter;\nvoid main()")
        variant=once(variant,"cinemaLinear(scene.rgb)*exp2(cinema.grade.x)","scene.rgb*texelFetch(sampler2D(exposureMeter,linearSampler),ivec2(0),0).x*exp2(cinema.grade.x)")
        if mode=="catalog_grade":
            # Preserve the mid-grey pivot and its derivative. The linear extension
            # below grey cuts every positive input below .18*(1-1/contrast) to black.
            variant=once(variant,"c=(c-.18)*cinema.grade.z+.18;",
                "c=mix(.18*pow(clamp(c/.18,0.,1.),vec3(cinema.grade.z)),"
                "(c-.18)*cinema.grade.z+.18,greaterThanEqual(c,vec3(.18)));")
    elif mode=="water": variant=water(src)
    elif mode in ("catalog_raster","catalog_surface"):
        variant=surface(src,mode=="catalog_surface")
        model=Path(source).with_name("warvk_spectral_surface.glsl")
        dependencies.append(model)
        material=model.read_text(encoding="utf-8")
        material=once(material,"vec3 spectralSurface(", "layout(binding=14) uniform texture2D diffuseDome;\nvec3 spectralSurface(")
        material=once(material,"sampler2D(skyView,linearSampler),domeUv(d)", "sampler2D(diffuseDome,linearSampler),domeUv(d)")
        variant=once(variant,'#include "warvk_spectral_surface.glsl"',material)
    elif mode in ("raster","surface"): variant=surface(src,mode=="surface")
    elif mode in ("cloud","environment"): variant=cloud(src,mode=="environment")
    else: raise ValueError(mode)
    if variant.count("void main()")!=1:raise ValueError("variant lost its entry point")
    Path(dest).write_text(variant,encoding="utf-8")
    def make_path(path):
        return Path(path).as_posix().replace(" ",chr(92)+" ")
    Path(depfile).write_text(make_path(dest)+": "+" ".join(map(make_path,dependencies))+"\n",encoding="utf-8")
