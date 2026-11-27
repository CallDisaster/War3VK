// Linear RGB radiance with photopic Y in cd/m2. The catalog flux is in lux.
layout(std140,binding=20) uniform CatalogFrame {
    vec4 eqX,eqY,eqZ,airglow,emission,style,background,brightFlux;
} cat;
layout(binding=16) uniform texture2D skyAtlas;
layout(binding=17) uniform texture2D figureAtlas;
layout(binding=18) uniform texture2D starCells;
layout(binding=19) uniform texture2D starRecords;
layout(binding=21) uniform texture2D dustColumn;
layout(binding=22) uniform texture2D stellarSource;
layout(binding=23) uniform texture2D extinctionColumns;
vec3 equatorial(vec3 v){return vec3(dot(cat.eqX.xyz,v),dot(cat.eqY.xyz,v),dot(cat.eqZ.xyz,v));}
vec4 mapLevel(texture2D img,vec2 uv,int level){
    ivec2 size=textureSize(sampler2D(img,linearSampler),level);
    vec2 p=uv*vec2(size)-.5;ivec2 i=ivec2(floor(p));vec2 f=fract(p);
    ivec2 a=ivec2((i.x+size.x)%size.x,clamp(i.y,0,size.y-1));
    ivec2 b=ivec2((a.x+1)%size.x,clamp(i.y+1,0,size.y-1));
    return mix(mix(texelFetch(sampler2D(img,linearSampler),a,level),
                   texelFetch(sampler2D(img,linearSampler),ivec2(b.x,a.y),level),f.x),
               mix(texelFetch(sampler2D(img,linearSampler),ivec2(a.x,b.y),level),
                   texelFetch(sampler2D(img,linearSampler),b,level),f.x),f.y);
}
vec4 recordAt(int i){return texelFetch(sampler2D(starRecords,linearSampler),ivec2(i%2048,i/2048),0);}
float normalCDF(float x){
    float t=1./(1.+.2316419*abs(x));
    float tail=.39894228*exp(-.5*x*x)*t*(.31938153+t*(-.35656378+t*(1.78147794+t*(-1.82125598+1.33027443*t))));
    return x>=0.?1.-tail:tail;
}
float pixelWeight(float offset){
    float sigma=cat.emission.w;
    return normalCDF((offset+.5)/sigma)-normalCDF((offset-.5)/sigma);
}
float shell(float z,float height,float layer){
    float q=(6371.+height)/(6371.+layer);
    return inversesqrt(max(.0001,1.-q*q*(1.-z*z)));
}
vec3 nightRadiance(vec3 d,vec3 dx,vec3 dy,texture2D solar){
    float h=clamp(cinema.altitude.x+(cinema.eyeTime.z-cinema.altitude.y)*cinema.altitude.z,0.,99.);
    vec4 beam=textureLod(sampler2D(solar,linearSampler),opticalUv(h,d.z),0.);
    if(d.z<spectralHorizonMu(h,beam.a))return vec3(0);
    vec3 dir=equatorial(d),ex=equatorial(dx),ey=equatorial(dy);
    float ra=atan(dir.y,dir.x),dec=asin(clamp(dir.z,-1.,1.));
    vec2 uv=vec2(fract(.5-ra/(2.*skyPi)),.5-dec/skyPi);
    ivec2 cell=clamp(ivec2(fract(ra/(2.*skyPi))*360.,degrees(dec)+90.),ivec2(0),ivec2(359,179));
    ivec2 bin=ivec2(texelFetch(sampler2D(starCells,linearSampler),cell,0).xy);
    float xx=dot(ex,ex),xy=dot(ex,ey),yy=dot(ey,ey);
    float det=max(1.e-24,xx*yy-xy*xy),area=sqrt(det);
    vec3 stars=vec3(0);
    for(int i=0;i<bin.y;++i){
        int id=bin.x+2*i;
        vec3 delta=recordAt(id).xyz-dir;
        vec2 local=vec2(dot(delta,ex),dot(delta,ey));
        vec2 off=vec2(yy*local.x-xy*local.y,xx*local.y-xy*local.x)/det;
        if(max(abs(off.x),abs(off.y))<3.)
            stars+=recordAt(id+1).xyz*(pixelWeight(off.x)*pixelWeight(off.y)/area);
    }
    // RA texels narrow in solid angle toward the celestial poles.
    vec3 east=vec3(-sin(ra),cos(ra),0),north=cross(dir,east);
    vec2 fx=vec2(dot(ex,east)/max(.0001,cos(dec)),dot(ex,north));
    vec2 fy=vec2(dot(ey,east)/max(.0001,cos(dec)),dot(ey,north));
    float footprint=max(length(fx),length(fy))*float(textureSize(sampler2D(skyAtlas,linearSampler),0).x)/(2.*skyPi);
    float lod=clamp(log2(max(1.,footprint)),0.,float(textureQueryLevels(sampler2D(skyAtlas,linearSampler))-1));
    vec4 atlas=mix(mapLevel(skyAtlas,uv,int(lod)),mapLevel(skyAtlas,uv,int(ceil(lod))),fract(lod));
    // 1 R = 1e10/(4*pi) photons/(s m2 sr). Matrices below are CIE XYZ
    // at the line wavelength converted to linear sRGB; retain signed primaries
    // until the continuum and lines have been combined.
    vec3 ha=vec3(0.54619,-0.05533,-0.00415)*1.645e-7*atlas.a*cat.emission.y;
    vec3 outside=(atlas.rgb+cat.style.w*stars+ha)*cat.emission.z;
    float green=shell(d.z,h,cat.emission.x),red=shell(d.z,h,250.);
    vec3 glow=cat.airglow.w*green+cat.airglow.x*green*1.936e-7*vec3(0.26821,1.33167,-0.16743)
        +cat.airglow.y*red*1.714e-7*vec3(1.67438,-0.12533,-0.01823)
        +cat.airglow.z*green*1.834e-7*vec3(2.11244,0.45714,-0.09899);
    // J2000 ecliptic pole. Elongation is set by the authored sun direction.
    const vec3 pole=vec3(0.,-.3977772,.9174821);
    vec3 sun=equatorial(cinema.sun.xyz);
    float b=dot(dir,pole);
    vec3 along=dir-b*pole,toSun=sun-dot(sun,pole)*pole;
    float cosLon=dot(along,toSun)*inversesqrt(max(1.e-12,dot(along,along)*dot(toSun,toSun)));
    vec2 dustUv=(vec2(acos(clamp(cosLon,-1.,1.))/skyPi,abs(b))*vec2(127.,63.)+.5)/vec2(128.,64.);
    float column=textureLod(sampler2D(dustColumn,linearSampler),dustUv,0).r;
    // S10(V) equals the flux of one V=10 star distributed over one square degree.
    vec3 sunWhite=textureLod(sampler2D(solar,linearSampler),vec2(1),0).rgb;
    vec3 zodiacal=column*cat.background.x*8.33847e-7*sunWhite/max(.01,dot(sunWhite,vec3(.2126,.7152,.0722)));
    vec3 transfer=clamp(beam.rgb/max(sunWhite,vec3(.01)),0.,1.);
    float ground=cat.background.z;
    vec2 q=vec2(clamp((d.z+.25)/1.25,0.,1.),sqrt(clamp((h-ground)/(100.-ground),0.,1.)));
    vec2 columnsUv=(q*vec2(1023.,127.)+.5)/vec2(1024.,256.);
    float molecules=textureLod(sampler2D(extinctionColumns,linearSampler),columnsUv,0).r*cat.background.w;
    // Single Rayleigh scattering with the measured upper-hemisphere stellar
    // field as an isotropic source. Remove absorption from the extinction loss.
    vec3 tau=-log(max(transfer,vec3(1.e-10)));
    vec3 rayFraction=clamp(molecules*vec3(.00896,.01356,.0263)/max(tau,vec3(1.e-5)),0.,1.);
    vec3 scattered=texelFetch(sampler2D(stellarSource,linearSampler),ivec2(0),0).rgb*
        cat.emission.z*cat.background.y*rayFraction*(1.-transfer);
    vec3 rgb=max(vec3(0),(outside+glow)*max(beam.rgb,vec3(0))+zodiacal*transfer+scattered);
    rgb=max(vec3(0),mix(vec3(dot(rgb,vec3(.2126,.7152,.0722))),rgb,cat.style.x));
    if(cat.style.z!=1.){
        // Photographic power curve anchored at a dark-sky luminance, before
        // the atmospheric sky is added. Physical mode uses unit contrast.
        float y=dot(rgb,vec3(.2126,.7152,.0722));
        rgb*=pow(max(1.e-6,y/.00025),cat.style.z-1.);
    }
    if(cat.style.y!=0.)rgb+=mapLevel(figureAtlas,uv,0).r*vec3(.0008,.001,.003);
    return rgb;
}

