#version 460
#extension GL_GOOGLE_include_directive : require
#include "war3_sky_common.glsl"
#include "warvk_spectral_disc.glsl"
#include "war3_cinematic_sampler.glsl"
// bank: a map's cloud bank (game_sky.cpp): x present, y top z, z cover, w edge
// feather; bankRect: centre xy, half sides; bankLook: x billow noise per world
// unit, y billow height (world units), z albedo.
layout(std140,binding=1) uniform GameLight {vec4 gain; vec4 tune; vec4 sea; vec4 bank; vec4 bankRect; vec4 bankLook;};
layout(binding=2) uniform texture2D depthMap;
layout(binding=3) uniform texture2D exposure;
layout(binding=4) uniform texture2D solarBeam;
// The bank's billow field (warvk_game_sky_bank.comp), or any texture without a bank.
layout(binding=5) uniform texture2D bankField;
layout(binding=6) uniform texture2D dome;
layout(binding=7) uniform texture2D cloudLight;
layout(location=0) out vec4 color;

// The film grade's AgX curve, with the same white point.
vec3 agx(vec3 x) {
    const mat3 inset=mat3(.842479,.078434,.079223,.042328,.878469,.079166,.042375,.078434,.879143);
    vec3 t=clamp((log2(max(inset*x,vec3(1e-8)))+12.47393)/16.5,0.,1.);
    vec3 t2=t*t,t4=t2*t2;
    vec3 s=15.5*t4*t2-40.14*t4*t+31.96*t4-6.868*t2*t+.4298*t2+.1191*t-.00232;
    return pow(max(inverse(inset)*s,0.),vec3(2.2));
}
// ---- Cloud sea ----------------------------------------------------------
// The film's sea of cloud below the summit, as a lit 2D layer on the sphere at
// a top height. Seen nearly edge-on from the summit, the volumetric pass at
// game cost only drew a dark streaky band (11-27); a shaded surface holds up to
// its own horizon. sea: x on, y relief, z albedo, w bank soft depth. The top is
// the film's cinema.cloudLayer.y, or a map's cloud bank, whose sea also lies
// over the terrain below its top.
// Hoskins hash12: the cheaper two-line hash drew straight diagonal seams.
float seaHash(vec2 p){vec3 q=fract(vec3(p.xyx)*.1031);q+=dot(q,q.yzx+33.33);return fract((q.x+q.y)*q.z);}
float seaNoise(vec2 p){
    vec2 i=floor(p),f=fract(p),u=f*f*(3.-2.*f);
    return mix(mix(seaHash(i),seaHash(i+vec2(1,0)),u.x),mix(seaHash(i+vec2(0,1)),seaHash(i+vec2(1,1)),u.x),u.y);
}
// Octaves fade out as the pixel footprint (in noise units) outgrows them, so
// the far sea settles to its mean instead of shimmering.
float seaFbm(vec2 p,float footprint){
    float a=.5,s=0.,cell=1.;
    const mat2 r=mat2(.8,-.6,.6,.8);
    for(int i=0;i<6;i++){
        float keep=1.-smoothstep(.25,1.,footprint/cell);
        s+=a*mix(.5,seaNoise(p),keep);
        p=r*p*2.03+vec2(17.1,-9.3); a*=.5; cell*=.4926;
    }
    return s/(1.-exp2(-6.));
}
// The cloud along d: rgb radiance, a cover; tWorld the distance to the top in
// world units, or -1 where the ray misses it.
vec4 seaCloud(vec3 d,vec3 sunBeam,float pixelAngle,float topZ,float cover,out float tWorld){
    tWorld=-1.;
    float hEye=observerHeight();
    float hSea=cinema.altitude.x+(topZ-cinema.altitude.y)*cinema.altitude.z;
    if(hEye<=hSea+1e-4) return vec4(0);
    float tKm=boundary(groundRadius+hEye,d.z,groundRadius+hSea,true);
    if(tKm<=0.) return vec4(0);
    tWorld=tKm/cinema.altitude.z;
    vec2 world=cinema.eyeTime.xy+d.xy*tWorld;
    float k=cinema.cloudWind.z;
    vec2 q=(world-cinema.cloudWind.xy*cinema.eyeTime.w)*k;
    float graze=max(-d.z,.004);
    float footprint=tWorld*pixelAngle/graze*k;
    float e=.35;
    float c=seaFbm(q,footprint);
    float cx=seaFbm(q+vec2(e,0),footprint), cy=seaFbm(q+vec2(0,e),footprint);
    vec3 n=normalize(vec3(-(cx-c)/e*sea.y,-(cy-c)/e*sea.y,1.));
    float mask=smoothstep(1.-cover-.08,1.-cover+.12,c);
    vec3 s=cinema.sun.xyz;
    // Wrapped Lambert keeps the low dawn sun on the crests, troughs in shade;
    // a low sun also loses the troughs behind higher billows toward it.
    float lit=clamp((dot(n,s)+.25)/1.25,0.,1.)*smoothstep(.30,.75,c);
    vec2 toward=length(s.xy)>1e-4?normalize(s.xy):vec2(0);
    float ahead=seaFbm(q+toward*.3,footprint);
    float low=1.-smoothstep(.05,.45,s.z);
    lit*=1.-.65*low*smoothstep(0.,.10,ahead-c);
    float forward=hgPhase(dot(d,s),cinema.cloudPhase.x)*4.*skyPi;
    vec3 sunLight=sunBeam*cinema.sunTint.w*sea.z/skyPi*lit*mix(1.,forward,.12);
    vec3 zenith=texture(sampler2D(dome,linearSampler),domeUv(vec3(0,0,1))).rgb;
    vec3 side=texture(sampler2D(dome,linearSampler),domeUv(normalize(vec3(d.xy,.6)))).rgb;
    vec3 skyLight=sea.z*.5*(zenith+side)*(.55+.45*c);
    vec3 cloud=sunLight+skyLight;
    // Air between the summit and the sea, then the sea's own horizon haze.
    vec3 horizon=texture(sampler2D(dome,linearSampler),domeUv(normalize(vec3(d.xy,0.)))).rgb;
    float haze=1.-exp(-tKm/18.);
    cloud=mix(cloud,horizon,haze);
    return vec4(cloud,mask);
}
// ---- A map's cloud bank ------------------------------------------------------
// Seen from a summit, a flat shaded layer reads as a calm lake (11-27 probes).
// The bank's sea is a height field of billows below its top, marched in a few
// steps so crests hide the troughs behind them. Billows smaller than a pixel
// settle to their mean height, so the far sea stays still.
// The field is baked (warvk_game_sky_bank.comp) with a 32-cell period: x the
// height, yz its forward differences over a normal step. Hashing three octaves
// per sample cost 0.35 ms with the sea filling the screen (11-27).
const float bankPeriod=32., bankTexels=1024.;
vec3 bankSample(vec2 q){
    vec2 u=fract(q/bankPeriod);
    return textureLod(sampler2D(bankField,linearSampler),(u*bankTexels+1.)/(bankTexels+2.),0.).xyz;
}
// Distance from the eye along d (world units) to the bank top, or -1.
float bankTop(vec3 d,float z){
    float hEye=observerHeight();
    float h=cinema.altitude.x+(z-cinema.altitude.y)*cinema.altitude.z;
    if(hEye<=h+1e-4) return -1.;
    float t=boundary(groundRadius+hEye,d.z,groundRadius+h,true);
    return t>0.?t/cinema.altitude.z:-1.;
}
// The bank's cloud along d from t0 (where d meets the top): rgb radiance, a
// cover; tHit the distance to the billow surface.
vec4 bankCloud(vec3 d,vec3 sunBeam,float pixelAngle,float t0,out float tHit){
    float k=bankLook.x, amp=bankLook.y;
    vec2 wind=cinema.cloudWind.xy*cinema.eyeTime.w;
    float graze=max(-d.z,.004);
    // Billows under a pixel flatten toward the mean (b about .5).
    float keepAt=1.-smoothstep(.35,1.2,t0*pixelAngle/graze*k);
    tHit=t0;
    // Fully flattened billows put the surface at the top: no march.
    if(keepAt>0.){
        float t1=bankTop(d,bank.y-amp*keepAt);
        if(t1<t0) t1=t0;
        float tPrev=t0, gPrev=1.;
        tHit=t1;
        const int steps=10;
        for(int i=1;i<=steps;i++){
            float f=float(i)/float(steps), t=mix(t0,t1,f);
            float b=mix(.5,bankSample((cinema.eyeTime.xy+d.xy*t-wind)*k).x,keepAt);
            float g=(1.-b)-f;   // ray depth below the top against the billow's, in amp
            if(g<=0.){tHit=mix(tPrev,t,gPrev/max(gPrev-g,1e-5)); break;}
            tPrev=t; gPrev=g;
        }
    }
    vec2 q=(cinema.eyeTime.xy+d.xy*tHit-wind)*k;
    // The terms below scale with keep or fine; skip the fetches they zero.
    float keep=1.-smoothstep(.35,1.2,tHit*pixelAngle/graze*k);
    vec3 field=keep>0.?bankSample(q):vec3(.5,0.,0.);
    float b=field.x, slope=amp*k*keep;
    // Cauliflower detail on the billows: a finer field bends the normal too,
    // fading out once it is smaller than a pixel.
    float fine=1.-smoothstep(.35,1.2,tHit*pixelAngle/graze*k*4.);
    vec3 fineField=fine>0.?bankSample(q*4.+vec2(5.2,1.3)):vec3(.5,0.,0.);
    float bump=.07*amp*k*4.*fine;
    vec3 n=normalize(vec3(-field.y*slope-fineField.y*bump,-field.z*slope-fineField.z*bump,1.));
    float detail=mix(.5,fineField.x,fine);
    vec3 s=cinema.sun.xyz;
    // A low sun lights the faces turned to it and leaves the rest to the sky.
    float lit=clamp(dot(n,s)*1.15+.2,0.,1.);
    // A low sun loses the troughs behind higher billows toward it.
    if(keep>0.){
        vec2 toward=length(s.xy)>1e-4?normalize(s.xy):vec2(0);
        const float reach=700.;
        float ahead=bankSample(q+toward*reach*k).x;
        float rise=s.z/max(length(s.xy),1e-3)*reach/max(amp,1.);
        lit*=1.-.6*keep*smoothstep(0.,.25,ahead-b-rise);
    }
    float albedo=bankLook.z*(.85+.3*detail);
    float forward=hgPhase(dot(d,s),cinema.cloudPhase.x)*4.*skyPi;
    vec3 sunLight=sunBeam*cinema.sunTint.w*albedo/skyPi*lit*mix(1.,forward,.12);
    vec3 zenith=texture(sampler2D(dome,linearSampler),domeUv(vec3(0,0,1))).rgb;
    vec3 side=texture(sampler2D(dome,linearSampler),domeUv(normalize(vec3(d.xy,.6)))).rgb;
    // Troughs see less sky than crests.
    float open=.3+.7*mix(.5,b,keep);
    vec3 skyLight=albedo*.5*(zenith+side)*open;
    // The rest of a trough's hemisphere is billow walls, about half of them
    // turned to the sun: one bounce off them at a flat top's exposure. Without
    // it a low sun's shadows were the sky's blue alone (11-27 sweep); a cloud
    // sea's shadows at sunrise are warm grey. All walls lit flattened the sea.
    float meanLit=clamp(s.z*1.15+.2,0.,1.);
    vec3 bounce=sunBeam*cinema.sunTint.w*albedo/skyPi*meanLit*albedo*.5*(1.-open);
    vec3 cloud=sunLight+skyLight+bounce;
    vec3 horizon=texture(sampler2D(dome,linearSampler),domeUv(normalize(vec3(d.xy,0.)))).rgb;
    cloud=mix(cloud,horizon,1.-exp(-tHit*cinema.altitude.z/18.));
    float cover=bank.z;
    return vec4(cloud,smoothstep(1.-cover-.08,1.-cover+.12,mix(.5,b,keep)+.15*(detail-.5)));
}
void main() {
    vec2 xy=gl_FragCoord.xy-cinema.viewport.xy;
    if(any(lessThan(xy,vec2(0))) || any(greaterThanEqual(xy,cinema.viewport.zw))) discard;
    float depth=texelFetch(sampler2D(depthMap,linearSampler),ivec2(gl_FragCoord.xy),0).r;
    // An exact clear sample. With a 300000-unit far plane, the film's
    // approximate sky-depth threshold would paint over the distant mountains.
    bool clear=depth==cinema.depthRange.z;
    bool banked=bank.x>.5;
    if(!clear && !banked) discard;
    vec3 d=viewRay(gl_FragCoord.xy);
    float h=spectralObserverHeight();
    // The beam toward the sun, not along this pixel: below the horizon it is zero.
    vec3 sunBeam=spectralBeam(texture(sampler2D(solarBeam,linearSampler),opticalUv(h,cinema.sun.z)),h,cinema.sun.z);
    float pixelAngle=length(viewRay(gl_FragCoord.xy+vec2(1,0))-d);
    vec3 sky;
    float alpha=1.;
    if(clear) {
        vec3 tr=spectralBeam(texture(sampler2D(solarBeam,linearSampler),opticalUv(h,d.z)),h,d.z);
        sky=texture(sampler2D(dome,linearSampler),domeUv(d)).rgb
            + spectralCelestial(d,tr,1./max(cinema.viewport.z,cinema.viewport.w));
        // Past the terrain a bank's sea runs on to its own horizon.
        if(banked) {
            float t0=bankTop(d,bank.y), t;
            if(t0>0.) {
                vec4 c=bankCloud(d,sunBeam,pixelAngle,t0,t);
                sky=mix(sky,c.rgb,c.a);
            }
        } else if(sea.x>.5) {
            float t;
            vec4 c=seaCloud(d,sunBeam,pixelAngle,cinema.cloudLayer.y,cinema.cloudLayer.z,t);
            sky=mix(sky,c.rgb,c.a);
        }
    } else {
        // Terrain under a bank: the sea lies over it where the ray meets the
        // billows first, inside the bank's sides, fading in over sea.w of depth.
        // Terrain in front of the bank's top costs one intersection.
        float t0=bankTop(d,bank.y);
        vec3 ground=unproject(gl_FragCoord.xy,canonicalDepth(depth));
        float far=distance(ground,cinema.eyeTime.xyz);
        if(t0<0. || t0>=far || bank.y-ground.z<=0.) discard;
        float t;
        vec4 c=bankCloud(d,sunBeam,pixelAngle,t0,t);
        vec2 inside=bankRect.zw-abs(cinema.eyeTime.xy+d.xy*t-bankRect.xy);
        float edge=bank.w>0.?smoothstep(0.,bank.w*min(bankRect.z,bankRect.w),min(inside.x,inside.y))
                            :step(0.,min(inside.x,inside.y));
        // Ground the billows reach, or just under the top, shows through.
        alpha=c.a*edge*smoothstep(0.,sea.w,bank.y-ground.z)*smoothstep(0.,sea.w*.5,far-t);
        if(alpha<1./255.) discard;
        sky=c.rgb;
    }
    // Camera glare around the sun, the game having no bloom: a tight core and a
    // wide veil, each a normalised fraction of the irradiance transmitted toward
    // the sun, so it fades as the sun sinks into the air mass and is gone below
    // the horizon (11-27 first try used this pixel's beam and lit the night sky).
    {
        float angle=acos(clamp(dot(d,cinema.sun.xyz),-1.,1.));
        const float core=radians(1.), veil=radians(6.);
        float psf=tune.y*exp(-angle/core)/(2.*skyPi*core*core)
                 +tune.z*pow(1.+angle*angle/(veil*veil),-1.5)/(2.*skyPi*veil*veil);
        sky+=sunBeam*cinema.sunTint.w*psf;
    }
    if(clear && cinema.cloudPhase.w>0.5) {
        vec2 uv=gl_FragCoord.xy/vec2(textureSize(sampler2D(depthMap,linearSampler),0));
        vec4 cloud=texture(sampler2D(cloudLight,linearSampler),uv);
        sky=sky*cloud.a+cloud.rgb;
    }
    vec4 meter=texelFetch(sampler2D(exposure,linearSampler),ivec2(0),0);
    float scale=meter.x*(1228.8/32768.);
    // The film's law adapts only half the illuminance change (dark night, bright
    // day). A game camera must finish adapting in daylight or a map's sunrise and
    // noon skies clip: above tune.w lux take the other half, plus tune.x EV.
    float day=max(log2(max(meter.y,1e-6)/tune.w),0.);
    scale*=exp2(-.5*day+tune.x*smoothstep(0.,1.,day));
    // A camera framing a bank meters its sea as well as the sky. The sky's
    // meter reads horizontal illuminance, but billows facing a low sun take far
    // more light than a flat surface: at 1.3 and 4 degrees the tops clipped red
    // to cream (11-27 sweep). Compare the sea's mean radiance (bankCloud with a
    // flat top) with a white card lying flat under the same sun and sky, count
    // the sea as half the frame at full cover, and expose down by what it adds;
    // never up, so a twilight sea keeps the sky's exposure.
    if(banked){
        const vec3 lumaW=vec3(.2126,.7152,.0722);
        vec3 s=cinema.sun.xyz;
        vec2 toward=length(s.xy)>1e-4?normalize(s.xy):vec2(1,0);
        // The sky light: zenith and 31 degrees up across the sun's bearing, as
        // bankCloud's sky term. (Low samples toward a low sun sit in its aureole
        // and hid the sea's excess entirely.)
        vec2 across=vec2(-toward.y,toward.x);
        vec3 left=texture(sampler2D(dome,linearSampler),domeUv(normalize(vec3(across,.6)))).rgb;
        vec3 right=texture(sampler2D(dome,linearSampler),domeUv(normalize(vec3(-across,.6)))).rgb;
        vec3 zenith=texture(sampler2D(dome,linearSampler),domeUv(vec3(0,0,1))).rgb;
        float sunLum=dot(sunBeam,lumaW)*cinema.sunTint.w/skyPi;
        float skyLum=dot(.5*zenith+.25*(left+right),lumaW);
        float card=sunLum*max(s.z,0.)+skyLum;
        float seaLum=bankLook.z*(sunLum*clamp(s.z*1.15+.2,0.,1.)+skyLum*.65);
        float frame=mix(1.,seaLum/max(card,1e-6),.5*bank.z);
        scale/=max(frame,1.);
    }
    // A short shoulder at the film white point preserves the twilight midtones.
    // Scale RGB together so the bright forward-scattering lobe retains its hue.
    vec3 exposed=max(sky*gain.rgb*gain.w*scale*1.28,vec3(0));
    float peak=max(exposed.r,max(exposed.g,exposed.b));
    const float knee=1.40, white=1.45;
    if(peak>knee) {
        float excess=peak-knee;
        exposed*= (knee+excess/(1.+excess/(white-knee)))/peak;
        // Far past white a sensor clips to white, not to the hue's brightest
        // shade: the sun disc burns white inside its glow.
        float burn=1.-exp(-.08*max(peak/white-1.,0.));
        exposed=mix(exposed,vec3(max(exposed.r,max(exposed.g,exposed.b))),burn);
    }
    vec3 display=agx(exposed)/agx(vec3(white));
    color=vec4(cinemaSrgb(display),alpha);
}
