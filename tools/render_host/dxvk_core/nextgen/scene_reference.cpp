#include "scene_reference.h"
#include <cstring>
#include <algorithm>
#include <cmath>
#include <set>

namespace warvk::cinema {
namespace {
using Vec=std::array<double,3>;
Vec sub(Vec a,Vec b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
double dot(Vec a,Vec b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
Vec cross(Vec a,Vec b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
// Intersect three planes from the forward raster projection in double precision.
// Independent of the inverse matrix and far-plane factorization used by the GPU.
Vec screenPoint(const Matrix4& vp,double x,double y,double z,bool eye=false) {
  const double ndc[]={x,y,z};
  Vec planes[3],rhs{};
  for(unsigned r=0;r<3;++r){
    unsigned row=eye && r==2?3:r;
    for(unsigned c=0;c<3;++c) planes[r][c]=vp[c][row]-ndc[r]*vp[c][3];
    rhs[r]=ndc[r]*vp[3][3]-vp[3][row];
  }
  const Vec a=cross(planes[1],planes[2]),b=cross(planes[2],planes[0]),c=cross(planes[0],planes[1]);
  const double det=dot(planes[0],a);
  if(std::abs(det)<1e-20)throw std::runtime_error("singular reference projection");
  Vec out;
  for(unsigned k=0;k<3;++k)out[k]=(rhs[0]*a[k]+rhs[1]*b[k]+rhs[2]*c[k])/det;
  return out;
}
Vec position(const rt::core::MeshVertex& v){return {v.x,v.y,v.z};}
struct Box { Vec lo{INFINITY,INFINITY,INFINITY},hi{-INFINITY,-INFINITY,-INFINITY}; };
bool crosses(const Box& box,Vec o,Vec d,double tmin,double tmax){
  for(unsigned k=0;k<3;++k){
    if(std::abs(d[k])<1e-18){ if(o[k]<box.lo[k] || o[k]>box.hi[k]) return false; continue; }
    auto a=(box.lo[k]-o[k])/d[k],b=(box.hi[k]-o[k])/d[k];
    tmin=std::max(tmin,std::min(a,b));tmax=std::min(tmax,std::max(a,b));
    if(tmin>tmax) return false;
  }
  return true;
}
struct Local {uint32_t mesh;Vec origin;Vec inv[3];};
int mirror(int x,int size){int i=x%(2*size);if(i<0)i+=2*size;return i<size?i:2*size-1-i;}
double sample(const rt::core::AlphaView& im,double u,double v){
  if(im.texels.size()==1) return im.texels[0]/255.;
  auto fx=u*im.width-.5,fy=v*im.height-.5;int x=int(std::floor(fx)),y=int(std::floor(fy));fx-=x;fy-=y;
  double value=0;
  for(int j=0;j<2;++j)for(int i=0;i<2;++i)
    value+=im.texels.at(size_t(mirror(y+j,im.height))*im.width+mirror(x+i,im.width))*(i?fx:1-fx)*(j?fy:1-fy);
  return value/255.;
}
struct Hit {double t=1e7;bool masked=false;};
struct Reference {
  const rt::core::IndexedSet& scene;std::vector<Box> bounds;std::vector<Local> locals;
  Reference(const rt::core::IndexedSet& s,const std::vector<rt::core::PosedMesh>& poses):scene(s),bounds(s.meshes.size()){
    for(size_t i=0;i<s.meshes.size();++i)for(auto& v:s.meshes[i].vertices)for(unsigned k=0;k<3;++k){
      auto x=position(v)[k];bounds[i].lo[k]=std::min(bounds[i].lo[k],x);bounds[i].hi[k]=std::max(bounds[i].hi[k],x);
    }
    for(auto& p:poses){
      const auto& m=p.matrix;Vec a{m[0],m[4],m[8]},b{m[1],m[5],m[9]},c{m[2],m[6],m[10]};
      Local l{p.mesh,{m[3],m[7],m[11]},{cross(b,c),cross(c,a),cross(a,b)}};
      double det=dot(a,l.inv[0]);if(det==0)throw std::invalid_argument("singular reference instance");
      for(auto& row:l.inv)for(auto& x:row)x/=det;
      locals.push_back(l);
    }
  }
  Hit trace(Vec o,Vec d,double tMin,bool primary,bool cutout) const{
    Hit hit;
    for(auto& l:locals){
      const auto& mesh=scene.meshes[l.mesh];if(mesh.masked && !cutout)continue;
      Vec localO,localD;for(unsigned i=0;i<3;++i){localO[i]=dot(l.inv[i],sub(o,l.origin));localD[i]=dot(l.inv[i],d);}
      if(!crosses(bounds[l.mesh],localO,localD,tMin,hit.t))continue;
      for(size_t i=0;i<mesh.indices.size();i+=3){
        const auto& a=mesh.vertices[mesh.indices[i]];const auto& b=mesh.vertices[mesh.indices[i+1]];const auto& c=mesh.vertices[mesh.indices[i+2]];
        Vec e1=sub(position(b),position(a)),e2=sub(position(c),position(a));
        Vec q=cross(localD,e2);double det=dot(e1,q);
        if(std::abs(det)<1e-13 || (primary && !mesh.doubleSided && det<0))continue;
        Vec h=sub(localO,position(a));double u=dot(h,q)/det;if(u<0 || u>1)continue;
        Vec r=cross(h,e1);double v=dot(localD,r)/det;if(v<0 || u+v>1)continue;
        double t=dot(e2,r)/det;if(t<tMin || t>=hit.t)continue;
        double w=1-u-v;
        if(mesh.masked && sample(scene.textures[mesh.texture],w*a.u+u*b.u+v*c.u,w*a.v+u*b.v+v*c.v)*
            (w*a.alpha+u*b.alpha+v*c.alpha)*mesh.baseAlpha<mesh.cutoff)continue;
        hit={t,mesh.masked};if(!primary)return hit;
      }
    }
    return hit;
  }
};
}
void writeSceneReference(std::ostream& out,const rt::core::IndexedSet& s,const std::vector<rt::core::PosedMesh>& poses,
                         const Look& look,uint32_t w,uint32_t h,const float* depth,const rt::core::SunResults& result){
  const auto& results=result.pixels;
  Reference reference(s,poses);const auto& f=look.u;
  Vec eye=screenPoint(f.viewProj,0,0,0,true),sun{f.sun.x,f.sun.y,f.sun.z};
  std::set<size_t> selected;
  for(unsigned j=0;j<6;++j)for(unsigned i=0;i<8;++i)selected.insert((size_t((2*j+1)*h/12)*w+(2*i+1)*w/16)/191*191);
  // Exercise rejected and accepted leaf candidates, in addition to the uniform grid.
  unsigned holes=0,leaves=0;
  for(size_t i=0;i<results.size() && (holes<8 || leaves<8);i+=191){
    auto r=results[i];if(!(r&0x1fffffff) || r>>31)continue;
    auto& added=(r&0x40000000)?leaves:holes;
    if(added<8){selected.insert(i);++added;}
  }
  size_t visible=0,alphaPrimary=0,primaryErrors=0,opaqueErrors=0,maskErrors=0;double worst=0;
  double maxOrigin=0,maxAlpha=0;unsigned alphaChecks=0,uvErrors=0,rejected=0;
  out<<",\"reference_samples\":[";bool first=true;
  for(size_t i:selected){
    const float z=depth[i];float x=2.f*float(i%w)/float(w)-1.f,y=1.f-2.f*float(i/w)/float(h);
    auto unproject=[&](float v){
      return screenPoint(f.viewProj,x,y,(double(v)-f.depthRange.x)*f.depthRange.y);
    };
    // Unproject a mid-depth point for the primary direction (far-plane w can be ill-conditioned).
    Vec dir=sub(unproject(.5f),eye);double len=std::sqrt(dot(dir,dir));for(auto& a:dir)a/=len;
    Hit primary=reference.trace(eye,dir,0,true,true);
    bool got=primary.t<1e7,valid=z!=f.depthRange.z;
    double error=0;
    if(got && valid){
      auto clip=f.viewProj*Vector4{float(eye[0]+dir[0]*primary.t),float(eye[1]+dir[1]*primary.t),float(eye[2]+dir[2]*primary.t),1};
      error=std::abs(double(clip.z/clip.w)-z);worst=std::max(worst,error);alphaPrimary+=primary.masked;
    }
    bool badPrimary=got!=valid || error>0.00002;
    primaryErrors+=badPrimary;
    bool opaque=false,masked=false;
    if(valid){
      ++visible;uint32_t bits;std::memcpy(&bits,&z,4);bits=f.depthRange.w>0?std::max(bits,2u)-2u:bits+2;
      float nearDepth;std::memcpy(&nearDepth,&bits,4);auto o=unproject(nearDepth);
      const auto& proof=result.witnesses.at(i/rt::core::WitnessStride);
      Vec gpuO{proof.origin[0],proof.origin[1],proof.origin[2]};Vec delta=sub(o,gpuO);
      maxOrigin=std::max(maxOrigin,std::sqrt(dot(delta,delta)));
      if(proof.ids[2]){
        rejected+=proof.ids[3];
        auto& mesh=s.meshes.at(proof.ids[0]);auto tri=3ull*proof.ids[1];double bary[]={1.-proof.bary[0]-proof.bary[1],proof.bary[0],proof.bary[1]};
        double uv[2]{};for(unsigned k=0;k<3;++k){auto& v=mesh.vertices.at(mesh.indices.at(tri+k));uv[0]+=bary[k]*v.u;uv[1]+=bary[k]*v.v;}
        uvErrors+=std::abs(uv[0]-proof.uvAlpha[0])>1e-4 || std::abs(uv[1]-proof.uvAlpha[1])>1e-4;
        double sampled=sample(s.textures.at(mesh.texture),uv[0],uv[1]);
        maxAlpha=std::max(maxAlpha,std::abs(sampled-proof.uvAlpha[2]));++alphaChecks;
      }
      o=gpuO;
      opaque=reference.trace(o,sun,.04,false,false).t<1e7;masked=reference.trace(o,sun,.04,false,true).t<1e7;
      opaqueErrors+=opaque!=bool(results[i]&0x20000000);maskErrors+=masked!=bool(results[i]&0x40000000);
    }
    if(!first)out<<',';first=false;
    out<<'['<<i%w<<','<<i/w<<','<<valid<<','<<got<<','<<error<<','<<opaque<<','<<masked<<','<<results[i]<<']';
  }
  out<<"],\"reference\":{\"samples\":"<<selected.size()<<",\"visible\":"<<visible<<",\"primary_mask_hits\":"<<alphaPrimary
     <<",\"depth_or_coverage_errors\":"<<primaryErrors<<",\"max_depth_error\":"<<worst
     <<",\"rejected_sample_candidates\":"<<rejected<<",\"alpha_checks\":"<<alphaChecks<<",\"max_alpha_error\":"<<maxAlpha<<",\"uv_errors\":"<<uvErrors<<",\"max_origin_delta\":"<<maxOrigin
     <<",\"opaque_errors\":"<<opaqueErrors<<",\"cutout_errors\":"<<maskErrors<<'}';
}
}
