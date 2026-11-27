// The panorama uses equal-area cells in longitude and z. Every texel at a
// mip level subtends the same solid angle, including cells at a pole.
const float farField=1e7;
const vec3 luminance=vec3(.2126,.7152,.0722);
vec2 environmentUv(vec3 d){
  return vec2(atan(d.y,d.x)/(2*pi)+.5,d.z*.5+.5);
}
vec3 environmentLight(vec3 d,float level){
  return textureLod(skyTables[2],environmentUv(d),level).rgb;
}
mat3 frameFor(vec3 n){
  vec3 t=normalize(cross(abs(n.z)>.95?vec3(0,1,0):vec3(0,0,1),n));
  return mat3(t,cross(n,t),n);
}
vec2 quadrature(int i,int count){
  return vec2((float(i)+.5)/float(count),fract(float(bitfieldReverse(uint(i)))*2.32830643654e-10+.381966011));
}
vec3 cosineDirection(vec2 u){
  float r=sqrt(u.x),az=2*pi*u.y;
  return vec3(r*cos(az),r*sin(az),sqrt(1-u.x));
}
// GGX visible normals. Sampling the projected visible distribution cancels
// the unstable D/(4 N.V) factor close to a grazing view.
vec3 sampleVisibleNormal(vec3 v,float a,vec2 u){
  vec3 stretched=normalize(vec3(a*v.xy,max(.0001,v.z)));
  vec3 t=stretched.z<.9999?normalize(cross(vec3(0,0,1),stretched)):vec3(1,0,0);
  float az=2*pi*u.y,r=sqrt(u.x),x=r*cos(az),y=r*sin(az);
  float s=.5*(1+stretched.z);
  y=mix(sqrt(max(0,1-x*x)),y,s);
  vec3 h=x*t+y*cross(stretched,t)+sqrt(max(0,1-x*x-y*y))*stretched;
  return normalize(vec3(a*h.xy,max(0,h.z)));
}
float smithLambda(float cosine,float a2){
  return .5*(sqrt(1+a2*max(0,1-cosine*cosine)/max(1e-8,cosine*cosine))-1);
}
struct Hit {vec3 p,ng,n,albedo;};
bool intersectSet(vec3 p,vec3 ng,vec3 dir,bool twoSided,bool fetchMaterial,out Hit hit){
  float facing=dot(ng,dir);
  if(!twoSided && facing<=0)return true;
  float eps=originEpsilon(p);
  vec3 origin=p+ng*(facing>=0?eps:-eps);
#ifdef TRANSPORT_TERMS
  if(fetchMaterial)++rayCounts.y;else ++rayCounts.x;
#endif
  rayQueryEXT q;
  rayQueryInitializeEXT(q,scene,fetchMaterial?gl_RayFlagsNoneEXT:gl_RayFlagsTerminateOnFirstHitEXT,
                        3u,origin,eps*.5,dir,farField);
  while(rayQueryProceedEXT(q)){
#ifdef TRANSPORT_TERMS
    ++rayCounts.w;
#endif
    Mesh m=mesh[rayQueryGetIntersectionInstanceCustomIndexEXT(q,false)];
    uint i=m.offsets.y+3u*rayQueryGetIntersectionPrimitiveIndexEXT(q,false);
    vec2 b=rayQueryGetIntersectionBarycentricsEXT(q,false);
    vec3 a=(1-b.x-b.y)*uvAlpha(m.offsets.x,index[i])+b.x*uvAlpha(m.offsets.x,index[i+1])+b.y*uvAlpha(m.offsets.x,index[i+2]);
    if(textureLod(alphaMaps[nonuniformEXT(m.offsets.z)],a.xy,0).a*m.alpha.x*a.z>=m.alpha.y)
      rayQueryConfirmIntersectionEXT(q);
  }
  if(rayQueryGetIntersectionTypeEXT(q,true)==gl_RayQueryCommittedIntersectionNoneEXT)return false;
  if(!fetchMaterial)return true;
#ifdef TRANSPORT_TERMS
  ++rayCounts.z;
#endif
  Mesh m=mesh[rayQueryGetIntersectionInstanceCustomIndexEXT(q,true)];
  uint start=m.offsets.y+3u*rayQueryGetIntersectionPrimitiveIndexEXT(q,true);
  vec2 b=rayQueryGetIntersectionBarycentricsEXT(q,true);
  vec3 w=vec3(1-b.x-b.y,b);
  vec2 uv=vec2(0);vec3 sn=vec3(0),tint=vec3(0),position[3];
  for(int k=0;k<3;++k){
    uint v=index[start+k],o=(m.offsets.x+v)*6,extra=m.offsets.w+2*v;
    position[k]=vec3(vertex[o],vertex[o+1],vertex[o+2]);
    uv+=w[k]*vec2(vertex[o+4],vertex[o+5]);
    sn+=w[k]*octDecode(unpackSnorm2x16(floatBitsToUint(vertex[extra])));
    tint+=w[k]*unpackUnorm4x8(floatBitsToUint(vertex[extra+1])).rgb;
  }
  mat3 normalMatrix=transpose(mat3(rayQueryGetIntersectionWorldToObjectEXT(q,true)));
  hit.ng=normalize(normalMatrix*cross(position[1]-position[0],position[2]-position[0]));
  hit.n=normalize(normalMatrix*sn);
  bool backFace=dot(hit.ng,-dir)<0;
  if(backFace)hit.ng=-hit.ng;
  if(dot(hit.n,hit.ng)<0)hit.n=-hit.n;
  hit.p=origin+dir*rayQueryGetIntersectionTEXT(q,true);
  uint instanceTint=floatBitsToUint(m.alpha.z)+4*rayQueryGetIntersectionInstanceIdEXT(q,true);
  vec3 texel=textureLod(alphaMaps[nonuniformEXT(m.offsets.z)],uv,0).rgb;
  vec3 linear=mix(texel/12.92,pow((texel+.055)/1.055,vec3(2.4)),greaterThan(texel,vec3(.04045)));
  hit.albedo=linear*m.baseMetal.rgb*(1-m.baseMetal.w)*tint*vec3(vertex[instanceTint],vertex[instanceTint+1],vertex[instanceTint+2]);
  if(backFace && m.alpha.w==0)hit.albedo=vec3(0);
  return true;
}
// One sampled point per direct source at the secondary hit. The keyed light
// represents the coals; adding hit emission here would count the hearth twice.
vec3 secondary(Hit h,vec2 sampleUv){
  vec3 e=vec3(0);
  vec3 disc=cosineDirection(sampleUv);
  vec3 d=normalize(f.sun.xyz+frameFor(f.sun.xyz)*vec3(disc.xy*tan(f.sun.w),0));
  float height=max(0,f.altitude.x+(h.p.z-f.altitude.y)*f.altitude.z);
  float limb=-sqrt(height*(12720+height))/(6360+height);
  float nl=max(0,dot(h.n,d));
  if(d.z>=limb && nl>0 && dot(h.ng,d)>0){
    float tr=f.altitude.w>0?textureLod(skyTables[1],.5+.5*vec2(disc.x,-disc.y),0).a:1;
    vec2 uv=vec2(.5+.5*d.z,sqrt(clamp(height,.05,100)*.01));
    e=nl*tr*textureLod(skyTables[0],uv,0).rgb*f.tint.rgb*f.tint.w*f.keyTint.rgb*visible(h.p,h.ng,d,farField,false);
  }
  for(int j=0;j<4;++j){
    Fire light=f.fires[j];
    if(light.colorIntensity.w<=0)continue;
    vec3 delta=light.posRadius.xyz-h.p;float dist=length(delta),r=light.posRadius.w;
    if(dist>=light.parameters.x || dist<1e-5)continue;
    float hyp=sqrt(dist*dist+r*r),c=mix(1.0,dist/hyp,sampleUv.x);
    vec2 az=vec2(cos(2*pi*sampleUv.y),sin(2*pi*sampleUv.y));
    d=frameFor(delta/dist)*vec3(sqrt(max(0,1-c*c))*az,c);
    float limit=dist/max(1e-8,c);
    nl=max(0,dot(h.n,d));if(nl<=0 || dot(h.ng,d)<=0)continue;
    float w=1-pow(dist/light.parameters.x,4);
    e+=nl*visible(h.p,h.ng,d,limit,false)*light.colorIntensity.rgb*light.colorIntensity.w*w*w*2*r*r/(hyp*(hyp+dist));
  }
  return h.albedo*e/pi;
}
// Filter only samples on the same local surface. Normal variance adds to
// the microfacet slope variance and also widens analytic light highlights.
void filterNormals(ivec2 xy,vec3 p,vec3 ng,inout vec3 n,inout float rough){
  vec3 sum=n;float count=1;
  ivec2 size=fine?textureSize(coverage[0],0):textureSize(surfaces[0],0);
  for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
    if(i==0 && j==0)continue;
    ivec2 at=clamp(xy+ivec2(i,j),ivec2(0),size-1);
    vec4 other=materialAt(0,at);
    if(other.w<=0 || length(other.xyz-p)>max(.25,.009*length(f.eye.xyz-p)))continue;
    vec4 normals=materialAt(1,at);
    if(dot(octDecode(normals.xy),ng)<.96)continue;
    sum+=octDecode(normals.zw);count+=1;
  }
  float variance=clamp(1-length(sum)/count,0,1);
  if(dot(sum,sum)>1e-8)n=normalize(sum);
  rough=pow(min(1,pow(rough,4)+2*variance),.25);
}
void integrateSet(vec3 p,vec3 ng,vec3 n,vec3 v,vec4 base,float rough,vec3 transmission,bool twoSided,
                  int term,out vec3 diffuse,out vec3 specular,out vec3 bounce){
  diffuse=specular=bounce=vec3(0);
  int count=int(f.integrator.x);
  bool diffuseRay=term==0 || term==3 || term==5 || term>=9, bounceRay=(term==0 || term==5) && f.scales.y>0;
  bool specRay=term==0 || term==4;
  bool fetchHit=bounceRay || term==10;
  mat3 basis=frameFor(n);vec3 localV=transpose(basis)*v;
  float a=rough*rough,a2=a*a;
  vec3 f0=mix(vec3(.04),base.rgb,base.w);
  bool separate=f.scales.z>0 && !(twoSided && any(greaterThan(transmission,vec3(0))));
  vec3 diffuseColor=base.rgb*(1-base.w)*(1-f0);
  for(int i=0;i<count;++i){
    vec2 u=quadrature(i,count);
    if(diffuseRay){
      int envCount=count/2,cosCount=count-envCount;
      bool leaf=twoSided && any(greaterThan(transmission,vec3(0)));
      int backs=leaf?cosCount/4:0, k=i/2;
      vec3 dir;
      float skyPdf;
      if((i&1)!=0){
        vec4 sampleRecord=texelFetch(skyTables[3],ivec2(k,0),0);
        dir=sampleRecord.xyz;skyPdf=sampleRecord.w;
      }else{
        bool underside=leaf && backs>0 && k<backs;
        vec2 cs=quadrature(underside?k:k-backs,underside?backs:cosCount-backs);
        dir=basis*cosineDirection(cs)*(underside?-1:1);
        ivec2 size=textureSize(skyTables[2],0);
        ivec2 cell=clamp(ivec2(environmentUv(dir)*size),ivec2(0),size-1);
        float average=dot(texelFetch(skyTables[2],ivec2(0),textureQueryLevels(skyTables[2])-1).rgb,luminance);
        skyPdf=dot(texelFetch(skyTables[2],cell,0).rgb,luminance)/(4*pi*max(1e-10,average));
      }
      float cosine=dot(n,dir);
      if(cosine>=0 || leaf){
      float pdf=(envCount*skyPdf+(cosine>=0?cosCount-backs:backs)*abs(cosine)/pi)/count;
      vec3 weight=(cosine>=0?(separate?vec3(1):diffuseColor):transmission)*abs(cosine)/(pi*max(pdf,1e-10));
      if(twoSided || dot(ng,dir)>0){
        Hit hit;
        if(intersectSet(p,ng,dir,twoSided,fetchHit,hit)){
          if(term==10)diffuse+=weight*hit.albedo;
          if(bounceRay)bounce+=weight*secondary(hit,fract((float(i)+.5)*vec2(.754877666,.569840296)));
        }else diffuse+=weight*environmentLight(dir,count>=1024?0:2);
      }
    }
    }
    if(specRay && localV.z>0){
      vec3 h=sampleVisibleNormal(localV,a,u),l=reflect(-localV,h);
      if(l.z<=0)continue;
      vec3 dir=basis*l;
      if(visible(p,ng,dir,farField,twoSided)<=0)continue;
      vec3 fr=f0+(1-f0)*pow(1-clamp(dot(localV,h),0,1),5);
      float lv=smithLambda(localV.z,a2);
      float weight=(1+lv)/(1+lv+smithLambda(l.z,a2));
      float nh=h.z,den=nh*nh*(a2-1)+1;
      float pdf=max(1e-7,a2/(pi*den*den)/(1+lv)/(4*localV.z));
      float lod=count>=1024?0:max(0,.5*log2(131072.0/(4*pi*count*pdf)));
      specular+=fr*weight*environmentLight(dir,lod);
    }
  }
  diffuse*=f.scales.x/float(count);specular*=f.scales.w/float(count);bounce*=f.scales.y/float(count);
  if(term!=10)diffuse*=f.fillTint.rgb;
  if(f.scales.z>0){
    hitColour=diffuseColor;smoothable=separate;
    if(separate){diffuse*=diffuseColor;bounce*=diffuseColor;}
  }
}
