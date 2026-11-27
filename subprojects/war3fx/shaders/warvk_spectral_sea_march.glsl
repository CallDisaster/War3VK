// All lengths below are metres in the tangent frame of the scene datum.
#include "war3_sky_common.glsl"
#include "warvk_spectral_planet.glsl"
#include "war3_cinematic_sampler.glsl"
layout(local_size_x=8,local_size_y=8) in;
layout(binding=2) uniform texture2D sceneDepth;
layout(binding=3) uniform texture2D skyView;
layout(binding=4) uniform texture2D solarBeam;
layout(binding=10) uniform texture2D meanSky;
layout(binding=11) uniform texture3D airLight;
layout(binding=12) uniform texture3D airTransfer;
layout(binding=13) uniform texture2D atlas;
layout(binding=14) uniform texture2D skyDiffuse;
layout(std140,binding=1) uniform SeaSettings {vec4 diagnostic; vec4 shape; vec4 boundaryLayer;};
layout(binding=8,rgba16f) uniform writeonly image2D cloudLight;
#ifndef SEA_PANORAMA
layout(binding=9,r32f) uniform writeonly image2D sampleDistance;
#endif
float metresPerUnit(){return cinema.altitude.z*1000.;}
float datumRadius(){return (spectralPlanetRadiusKm+cinema.altitude.x)*1000.;}
float altitude(vec3 p){
    float r=datumRadius()+p.z;
    return p.z+dot(p.xy,p.xy)/(length(vec3(p.xy,r))+r);
}
// Factored intersection retains centimetric height without subtracting two Earth radii.
vec2 sphere(vec3 p,vec3 d,float level){
    float r=datumRadius();
    float b=dot(p.xy,d.xy)+(r+p.z)*d.z;
    float c=dot(p.xy,p.xy)+(p.z-level)*(2.*r+p.z+level);
    float discriminant=b*b-c;
    if(discriminant<0.)return vec2(1e20,-1e20);
    float q=-b-(b<0.?-1.:1.)*sqrt(discriminant);
    if(abs(q)<1e-8)return vec2(-b);
    float other=c/q;
    return vec2(min(q,other),max(q,other));
}
struct Deck {float bottom,top,size,relief,sigma,coverage;bool upper;};
vec2 segment(vec3 eye,vec3 d,float maxT,Deck deck){
    float fringe=(!deck.upper && boundaryLayer.z>0.)?6.*boundaryLayer.y:0.;
    vec2 interval=sphere(eye,d,deck.top+fringe);
    interval=vec2(max(0.,interval.x),min(maxT,interval.y));
    vec2 inner=sphere(eye,d,deck.bottom);
    if(inner.x<=interval.x && inner.y>interval.x)interval.x=inner.y;
    else if(inner.x>interval.x)interval.y=min(interval.y,inner.x);
    return interval;
}
vec3 billowTile(vec2 uv){
    vec2 size=vec2(textureSize(sampler2D(atlas,linearSampler),0));
    return textureLod(sampler2D(atlas,linearSampler),(fract(uv)*(size-2.)+1.)/size,0).rgb;
}
vec2 field(vec2 xy,float distanceM,Deck deck){
    vec2 drift=cinema.cloudWind.xy*metresPerUnit()*cinema.eyeTime.w;
    vec2 uv=(xy-drift)/(24.*deck.size);
    if(deck.upper)uv+=vec2(.313,.573);
    vec3 detail=billowTile(uv);
    const mat2 rotation=mat2(.6,.8,-.8,.6);
    vec3 bank=billowTile(rotation*uv*.318+vec2(.21,.38));
    // Smoothly homogenise sub-pixel lobes at grazing incidence. The same
    // density function continues through the far ranges and the tangent.
    float resolved=1.-smoothstep(24.*deck.size,90.*deck.size,distanceM);
    float regional=bank.g;
    float relief=.27*regional+.73*mix(.60,.62*detail.r+.19*detail.g+.19*bank.r,resolved);
    float humidity=.58*bank.g+.27*detail.g+.15*detail.b;
    float wet=deck.upper?smoothstep(.67-deck.coverage*.48,.95-deck.coverage*.48,humidity):
                        smoothstep(.34-deck.coverage*.5,.60-deck.coverage*.5,humidity);
    if(deck.upper){
        // The broad, unresolved part of a broken bank has vertical optical
        // depth -log(1-cover). Resolved lobes add local column variation.
        // A bank has finite geographical extent, anchored to the authored
        // valley centre. The lower sea has no such boundary.
        float coverDepth=-log(max(.001,1.-deck.coverage));
        wet=.30*coverDepth+.70*wet;
        float radius=length(xy-cinema.valley.xy*metresPerUnit());
        wet*=1.-smoothstep(.70*boundaryLayer.x,boundaryLayer.x,radius);
    }
    return vec2(deck.top-deck.relief*(1.-relief),wet);
}
float extinction(Deck deck,vec2 topWet,float z,float dist){
    float skin=min(deck.relief*.25,max(1.,deck.relief*.10+dist*.00025));
    return deck.sigma*topWet.y*smoothstep(-skin,skin,topWet.x-z)
           *smoothstep(deck.bottom,deck.bottom+skin,z);
}
vec3 incidentSky(vec3 n){
    vec2 uv=(domeUv(n)*vec2(31,16)+.5)/vec2(32,17);
    return textureLod(sampler2D(skyDiffuse,linearSampler),uv,0).rgb;
}
vec3 throughAir(vec3 light,vec3 d,float t){
    vec3 uv=vec3(domeUv(d),(clamp(log2(1.+t*.001)/7.,0.,1.)*15.+.5)/16.);
    return textureLod(sampler3D(airLight,linearSampler),uv,0).rgb
          +textureLod(sampler3D(airTransfer,linearSampler),uv,0).rgb*light;
}
vec3 fringeSource(vec3 p,vec3 d,float t,Deck deck){
    float h=cinema.altitude.x+altitude(p)*.001;
    vec3 normal=normalize(vec3(p.xy,datumRadius()+p.z));
    float mu=dot(normal,cinema.sun.xyz);
    vec3 ambient=texelFetch(sampler2D(meanSky,linearSampler),ivec2(0,0),0).rgb+
                 texelFetch(sampler2D(meanSky,linearSampler),ivec2(1,0),0).rgb;
    vec3 beam=spectralBeam(textureLod(sampler2D(solarBeam,linearSampler),opticalUv(h,mu),0),h,mu);
    float localTop=cinema.altitude.x+field(p.xy,t,deck).x*.001;
    if(diagnostic.x>=2. || mu<spectralHorizonMu(h,localTop))beam=vec3(0);
    return throughAir(ambient+beam*cinema.sunTint.w*hgPhase(dot(d,cinema.sun.xyz),cinema.cloudPhase.x),d,t);
}
vec3 sourceAt(vec3 p,vec3 d,float t,Deck deck){
    float stepM=deck.size*.028+min(t*.0006,deck.size*.20);
    vec2 q=field(p.xy,t,deck);
    vec2 gradient=vec2(field(p.xy+vec2(stepM,0),t,deck).x-q.x,
                       field(p.xy+vec2(0,stepM),t,deck).x-q.x)/stepM;
    vec3 up=normalize(vec3(p.xy,datumRadius()+p.z));
    vec3 n=normalize(up-vec3(gradient,0));
    bool underside=d.z>0. && altitude(p)<(deck.bottom+q.x)*.5;
    if(underside)n=-up;
    float z=altitude(p);
    float depth=max(0.,q.x-z)*q.y*deck.sigma;
    float through=max(q.x-deck.bottom,0.)*q.y*deck.sigma;
    vec3 diffuse=incidentSky(n);
    if(underside){
        // Diffuse two-stream transmission of a conservative slab.
        float diffuseTr=1./(1.+.75*through);
        diffuse=mix(incidentSky(n),incidentSky(up),diffuseTr);
    }
    float mu=dot(up,cinema.sun.xyz);
    float h=cinema.altitude.x+z*.001;
    vec3 beam=spectralBeam(textureLod(sampler2D(solarBeam,linearSampler),opticalUv(h,mu),0),h,mu)
              *cinema.sunTint.w;
    vec3 direct=vec3(0);
    if(diagnostic.x<2. && any(greaterThan(beam,vec3(0)))){
        float tau=0.,prev=0.;
        for(int i=0;i<8;i++){
            float end=deck.size*(exp2(float(i+1)*.72)-1.)*.17;
            vec3 at=p+cinema.sun.xyz*((prev+end)*.5);
            tau+=(end-prev)*extinction(deck,field(at.xy,t,deck),altitude(at),t);
            prev=end;
        }
        float ni=max(0.,dot(n,cinema.sun.xyz)),no=max(.035,abs(dot(n,d)));
        float phase=.9*hgPhase(dot(cinema.sun.xyz,d),cinema.cloudPhase.x)
                    +.1*hgPhase(dot(cinema.sun.xyz,d),cinema.cloudPhase.y);
        // Multiple scattering tends toward diffuse reflection in thick water
        // cloud. The single-scatter slab term covers the thin backlit edges.
        float escape=exp(-tau);
        float thin=exp(-through*(1.-cinema.cloudPhase.x)/max(no,.05));
        float single=ni/(ni+no)*mix(1./(4.*skyPi),phase,thin);
        direct=beam*escape*(single+ni/skyPi*(1.-exp(-through)));
    }
    // At depth the sky source tends to the diffuse field transmitted locally.
    return throughAir(diffuse/(1.+.35*depth)+direct,d,t);
}
struct MediumSample {vec3 light;float tr,moment;};
MediumSample integrate(vec3 eye,vec3 d,Deck deck,vec2 interval){
    MediumSample result=MediumSample(vec3(0),1.,0.);
    if(interval.y<=interval.x || deck.coverage<=0. || deck.sigma<=0.)return result;
    float span=interval.y-interval.x,t=interval.x;
    vec2 weights=vec2(0),moments=vec2(0);
    for(int i=0;i<96 && t<interval.y && result.tr>.001;i++){
        vec3 p=eye+d*t;
        float z=altitude(p);
        vec2 topWet=field(p.xy,t,deck);
        float skin=deck.relief*.12;
        float ds=max(span/94.,min(deck.size*.17,max(1.,skin*.48)));
        // Empty space above a resolved lobe can be skipped conservatively.
        ds=max(ds,min(deck.size*.33,max(0.,z-topWet.x-skin)*.50));
        ds=min(ds,interval.y-t);
        vec3 mid=p+d*(.5*ds);
        vec2 local=field(mid.xy,t+.5*ds,deck);
        float mz=altitude(mid);
        float body=extinction(deck,local,mz,t);
        float gap=mz-local.x;
        float fringe=deck.upper?0.:.001*boundaryLayer.z*local.y*cinema.cloudLayer.w*
            exp(-max(0.,gap)/boundaryLayer.y)*smoothstep(-boundaryLayer.y,0.,gap);
        float k=body+fringe,tr=exp(-ds*k);
        vec2 w=(result.tr*(1.-tr)/max(k,1e-12))*vec2(body,fringe);
        weights+=w;moments+=w*(t+.5*ds);
        result.tr*=tr;
        t+=ds;
    }
    if(weights.x>.00001){
        float distance=moments.x/weights.x;
        result.light=weights.x*sourceAt(eye+d*distance,d,distance,deck);
    }
    if(weights.y>.00001){
        float distance=moments.y/weights.y;
        result.light+=weights.y*fringeSource(eye+d*distance,d,distance,deck);
    }
    result.moment=moments.x+moments.y;
    return result;
}
MediumSample march(vec3 eye,vec3 d,float maxT){
    float units=metresPerUnit();
    float upperZ=(cinema.cirrus.x-cinema.altitude.y)*units;
    float ground=(texelFetch(sampler2D(solarBeam,linearSampler),ivec2(0),0).a-cinema.altitude.x)*1000.;
    vec2 groundHits=sphere(eye,d,ground);
    if(groundHits.x>0.)maxT=min(maxT,groundHits.x);
    float bottom=(cinema.cloudLayer.x-cinema.altitude.y)*units;
    float top=(cinema.cloudLayer.y-cinema.altitude.y)*units;
    Deck low=Deck(bottom,top,shape.x,min(top-bottom,shape.y),shape.z*cinema.cloudLayer.w,cinema.cloudLayer.z,false);
    Deck high=Deck(upperZ,upperZ+shape.w,shape.x*4.,shape.w*.80,
                   cinema.cirrus.z*4./shape.w,cinema.cirrus.y,true);
    vec2 a=segment(eye,d,maxT,low),b=segment(eye,d,maxT,high);
    MediumSample x=integrate(eye,d,low,a),y=integrate(eye,d,high,b);
    if(b.x<a.x)return MediumSample(y.light+y.tr*x.light,y.tr*x.tr,y.moment+y.tr*x.moment);
    return MediumSample(x.light+x.tr*y.light,x.tr*y.tr,x.moment+x.tr*y.moment);
}
bool atCloudLimb(vec3 eye,vec3 d,float pixelCone){
    float units=metresPerUnit();
    float top=(cinema.cloudLayer.y-cinema.altitude.y)*units;
    float h=altitude(eye);
    if(h<=top)return false;
    float r=datumRadius()+h;
    float upper=sqrt((h-top)*(2.*r-(h-top)))/r;
    float gap=h-top+min(shape.y,(cinema.cloudLayer.y-cinema.cloudLayer.x)*units);
    float lower=sqrt(gap*(2.*r-gap))/r;
    float mu=dot(normalize(vec3(eye.xy,datumRadius()+eye.z)),d);
    return mu>-lower-pixelCone && mu < -upper+pixelCone;
}
void main(){
    ivec2 p=ivec2(gl_GlobalInvocationID.xy),size=imageSize(cloudLight);
    if(any(greaterThanEqual(p,size)))return;
    vec2 uv=(vec2(p)+.5)/vec2(size);
    float units=metresPerUnit(),maxT=1.e8;
    vec3 eye=(cinema.eyeTime.xyz-vec3(0,0,cinema.altitude.y))*units;
#ifdef SEA_PANORAMA
    float az=(uv.x-.5)*2.*skyPi,z=2.*uv.y-1.;
    vec3 d=vec3(sqrt(max(0.,1.-z*z))*vec2(cos(az),sin(az)),z);
#else
    ivec2 depthSize=textureSize(sampler2D(sceneDepth,linearSampler),0);
    // The solar probe uses a 1x1 clear depth image and a 32x32 angular camera.
    vec2 pixel=uv*cinema.film.zw;
    float z=texelFetch(sampler2D(sceneDepth,linearSampler),ivec2(uv*vec2(depthSize)),0).r;
    vec3 d=viewRay(pixel);
    if(!skyDepth(z))maxT=distance(unproject(pixel,canonicalDepth(z)),cinema.eyeTime.xyz)*units;
#endif
    MediumSample sampleValue=MediumSample(vec3(0),1.,0.);
    if(cinema.cloudPhase.w>0.){
        sampleValue=march(eye,d,maxT);
#ifndef SEA_PANORAMA
        // Integrate the actual pixel footprint across the tangent. Keep the
        // centre raster depth at geometry silhouettes, where it is authoritative.
        if(skyDepth(z) && atCloudLimb(eye,d,2./float(size.y))){
            vec3 dx=viewRay(pixel+vec2(cinema.film.z/float(size.x),0))-d;
            vec3 dy=viewRay(pixel+vec2(0,cinema.film.w/float(size.y)))-d;
            sampleValue=MediumSample(vec3(0),0.,0.);
            for(int j=0;j<2;j++)for(int i=0;i<2;i++){
                vec3 sub=normalize(d+(float(i)-.5)*.5*dx+(float(j)-.5)*.5*dy);
                MediumSample tap=march(eye,sub,maxT);
                sampleValue.light+=tap.light*.25;
                sampleValue.tr+=tap.tr*.25;
                sampleValue.moment+=tap.moment*.25;
            }
        }
#endif
    }
#ifdef SEA_PANORAMA
    vec3 sky=textureLod(sampler2D(skyView,linearSampler),domeUv(d),0).rgb+celestial(d,vec3(0),1./1902.);
    imageStore(cloudLight,p,vec4(sampleValue.light+sampleValue.tr*sky,sampleValue.tr));
#else
    imageStore(cloudLight,p,vec4(sampleValue.light,sampleValue.tr));
    float dist=sampleValue.tr<.995?sampleValue.moment/(1.-sampleValue.tr):maxT;
    imageStore(sampleDistance,p,vec4(min(dist/units,1.e12)));
#endif
}
