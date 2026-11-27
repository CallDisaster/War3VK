#include "gltf_loader.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <numeric>

namespace warvk::cinema {
namespace {
void need(bool ok,const char* reason) {if(!ok) throw std::runtime_error(std::string("glTF: ")+reason);}
uint32_t word(const uint8_t* p) {uint32_t v; std::memcpy(&v,p,4); return v;}
size_t index(double d) {need(d>=0 && d<=UINT32_MAX && d==std::floor(d),"invalid unsigned integer"); return size_t(d);}
size_t field(const Json& j,const char* k,double fallback=-1){return index(j.number(k,fallback));}
Vector4 xyz(const float* p){return {p[0],p[1],p[2],0};}
Vector4 cross3(Vector4 a,Vector4 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x,0};}
float dp(Vector4 a,Vector4 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
Vector4 unit(Vector4 v,Vector4 fallback={0,0,1,0}){float n=dp(v,v);return n>1e-16f?v/std::sqrt(n):fallback;}
void store3(float* dst,Vector4 v){std::copy_n(v.data,3,dst);}
Matrix4 trs(Vector4 t,Vector4 q,Vector4 s) {
  float n=dxvk::length(q); need(n>1e-8f,"zero quaternion"); q=q/n;
  auto [x,y,z,w]=std::array<float,4>{q.x,q.y,q.z,q.w};
  Matrix4 m({1-2*(y*y+z*z),2*(x*y+z*w),2*(x*z-y*w),0},
            {2*(x*y-z*w),1-2*(x*x+z*z),2*(y*z+x*w),0},
            {2*(x*z+y*w),2*(y*z-x*w),1-2*(x*x+y*y),0},{t.x,t.y,t.z,1});
  for(int i=0;i<3;i++) m[i]*=s[i];
  return m;
}
std::vector<uint8_t> uriData(const std::string& uri,const fs::path& dir) {
  constexpr size_t limit=256u<<20;
  if(uri.rfind("data:",0)!=0) {
    need(uri.find(':')==uri.npos && uri.find('\0')==uri.npos && !fs::u8path(uri).has_root_path(),"expected local relative URI");
    std::string path;
    for(size_t i=0;i<uri.size();i++) {
      if(uri[i]!='%') {path+=uri[i]; continue;}
      need(i+2<uri.size(),"bad percent escape");
      int a=std::isxdigit(static_cast<unsigned char>(uri[i+1])),b=std::isxdigit(static_cast<unsigned char>(uri[i+2]));
      need(a&&b,"bad percent escape"); char c=char(std::stoi(uri.substr(i+1,2),nullptr,16));
      need(c && c!=':' && c!='\\' && c!='/',"invalid escaped path component"); path+=c; i+=2;
    }
    return readBytes(dir/fs::u8path(path),limit);
  }
  auto comma=uri.find(','); need(comma!=uri.npos && uri.substr(0,comma).find(";base64")!=uri.npos,"expected base64 data URI");
  std::string_view s(uri.data()+comma+1,uri.size()-comma-1); need(s.size()%4==0 && s.size()/4*3<=limit,"invalid base64 length");
  std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::vector<uint8_t> out; out.reserve(s.size()/4*3);
  for(size_t i=0;i<s.size();i+=4) {
    uint32_t v=0;unsigned pad=0;
    for(unsigned j=0;j<4;j++) {
      char c=s[i+j]; v<<=6;
      if(c=='='){need(i+4==s.size() && j>=2,"bad padding");++pad;continue;}
      auto d=alphabet.find(c);need(!pad && d!=alphabet.npos,"bad base64 digit");v|=d;
    }
    out.push_back(uint8_t(v>>16));if(pad<2)out.push_back(uint8_t(v>>8));if(!pad)out.push_back(uint8_t(v));
  }
  return out;
}
struct View {size_t buffer,offset,length,stride;};
struct Access {
  const uint8_t* data;size_t count,width,step,bytes;uint32_t type;bool normalized;
  double get(size_t i,size_t k) const {
    auto* p=data+i*step+k*bytes;
    if(type==5126){float f;std::memcpy(&f,p,4);need(std::isfinite(f),"non-finite attribute");return f;}
    uint32_t v=0;std::memcpy(&v,p,bytes);
    return normalized?double(v)/(bytes==1?255.0:bytes==2?65535.0:4294967295.0):double(v);
  }
};
}
Matrix4 instanceTransform(Vector4 t,Vector4 d,Vector4 s) {
  // Local XYZ Euler rotations in degrees; glTF quaternions use xyzw.
  constexpr float halfRad=.00872664626f;
  float x=d.x*halfRad,y=d.y*halfRad,z=d.z*halfRad;
  float a=std::cos(x),b=std::sin(x),c=std::cos(y),e=std::sin(y),f=std::cos(z),g=std::sin(z);
  return trs(t,{b*c*f-a*e*g,a*e*f+b*c*g,a*c*g-b*e*f,a*c*f+b*e*g},s);
}
void generateFrame(Primitive& p,bool normals,bool tangents) {
  size_t n=p.vertices.size();std::vector<Vector4> ns(n),ts(n),bs(n);
  for(size_t i=0;i<p.indices.size();i+=3) {
    auto a=p.indices[i],b=p.indices[i+1],c=p.indices[i+2];
    auto &v=p.vertices.at(a),&u=p.vertices.at(b),&w=p.vertices.at(c);
    auto e=xyz(u.position)-xyz(v.position),f=xyz(w.position)-xyz(v.position),face=cross3(e,f);
    float s=u.uv[0]-v.uv[0],t=u.uv[1]-v.uv[1],s2=w.uv[0]-v.uv[0],t2=w.uv[1]-v.uv[1],det=s*t2-s2*t;
    for(auto j:{a,b,c}) {
      ns[j]+=face;
      if(std::abs(det)>1e-10f){ts[j]+=(e*t2-f*t)/det;bs[j]+=(f*s-e*s2)/det;}
    }
  }
  for(size_t i=0;i<n;i++) {
    auto& v=p.vertices[i];auto normal=unit(normals?ns[i]:xyz(v.normal));store3(v.normal,normal);
    auto tangent=tangents?ts[i]:xyz(v.tangent);
    auto ortho=unit(cross3(std::abs(normal.z)>.9f?Vector4{0,1,0,0}:Vector4{0,0,1,0},normal));
    tangent=unit(tangent-normal*dp(normal,tangent),ortho);store3(v.tangent,tangent);
    if(tangents) v.tangent[3]=dp(cross3(normal,tangent),bs[i])<0?-1:1;
  }
}
Model loadGltf(const std::vector<uint8_t>& file,const fs::path& dir,bool yUp) {
  std::string_view json(reinterpret_cast<const char*>(file.data()),file.size());
  std::vector<uint8_t> bin;
  if(file.size()>=4 && word(file.data())==0x46546c67) {
    need(file.size()>=20 && word(file.data()+4)==2 && word(file.data()+8)==file.size(),"invalid GLB header");
    size_t i=12;bool first=true,hadBin=false;
    while(i<file.size()) {
      need(file.size()-i>=8,"truncated chunk");size_t size=word(file.data()+i);auto type=word(file.data()+i+4);i+=8;
      need(size%4==0 && size<=file.size()-i,"invalid chunk length");
      if(first){need(type==0x4e4f534a,"missing first JSON chunk");json={reinterpret_cast<const char*>(file.data()+i),size};first=false;}
      else if(type==0x004e4942){need(!hadBin,"duplicate BIN");bin.assign(file.begin()+i,file.begin()+i+size);hadBin=true;}
      else need(type!=0x4e4f534a,"duplicate JSON");
      i+=size;
    }
  }
  Json root=parseJson(json);need(root["asset"].str("version")=="2.0","version must be 2.0");
  need(root.list("extensionsRequired").empty(),"required glTF extension unsupported");
  std::vector<std::vector<uint8_t>> buffers;size_t total=0;
  for(auto& b:root.list("buffers")) {
    need(b.has("uri") || buffers.empty(),"missing buffer URI");
    auto data=b.has("uri")?uriData(b.str("uri"),dir):std::move(bin);
    auto required=field(b,"byteLength");need(required<=data.size(),"buffer shorter than declared");
    data.resize(required);total+=required;need(total<=512u<<20,"buffer budget exceeded");buffers.push_back(std::move(data));
  }
  std::vector<View> views;
  for(auto& v:root.list("bufferViews")){
    View view{field(v,"buffer"),field(v,"byteOffset",0),field(v,"byteLength"),field(v,"byteStride",0)};
    need(view.offset+view.length<=buffers.at(view.buffer).size(),"bufferView range");
    need(!view.stride || (view.stride>=4 && view.stride<=252 && view.stride%4==0),"byteStride");views.push_back(view);
  }
  auto accessor=[&](size_t i){
    const auto& a=root.list("accessors").at(i);need(!a.has("sparse"),"sparse accessor unsupported");
    const auto& v=views.at(field(a,"bufferView"));auto type=field(a,"componentType");
    size_t bytes=type==5121?1:type==5123?2:type==5125||type==5126?4:0;need(bytes,"componentType");
    auto name=a.str("type");size_t width=name=="SCALAR"?1:name=="VEC2"?2:name=="VEC3"?3:name=="VEC4"?4:0;
    size_t n=field(a,"count"), offset=field(a,"byteOffset",0), step=v.stride?v.stride:bytes*width;
    need(width && n && n<=16000000 && step>=bytes*width && offset+(n-1)*step+width*bytes<=v.length,"accessor range");
    return Access{buffers[v.buffer].data()+v.offset+offset,n,width,step,bytes,uint32_t(type),a.flag("normalized")};
  };
  Model out;
  for(auto& img:root.list("images")){
    std::vector<uint8_t> data;
    if(img.has("uri")) data=uriData(img.str("uri"),dir);
    else {auto& v=views.at(field(img,"bufferView"));auto begin=buffers[v.buffer].begin()+v.offset;data.assign(begin,begin+v.length);}
    out.images.push_back(decodeImage(data));
  }
  std::vector<Material> materials;
  for(auto& j:root.list("materials")){
    auto& p=j["pbrMetallicRoughness"];Material m;
    m.base=vector(p,"baseColorFactor",m.base,4);m.metallic=scalar(p,"metallicFactor",1,0,1);m.roughness=scalar(p,"roughnessFactor",1,0,1);
    m.emissive=vector(j,"emissiveFactor",m.emissive);m.normalScale=scalar(j["normalTexture"],"scale",1,-100,100);
    m.occlusion=scalar(j["occlusionTexture"],"strength",1,0,1);m.cutoff=scalar(j,"alphaCutoff",.5f,0,1);m.doubleSided=j.flag("doubleSided");
    auto alpha=j.str("alphaMode","OPAQUE");need(alpha=="MASK"||alpha=="BLEND"||alpha=="OPAQUE","alpha mode");
    m.alpha=alpha=="MASK"?Material::Mask:alpha=="BLEND"?Material::Blend:Material::Opaque;
    const Json* slots[]={&p["baseColorTexture"],&j["normalTexture"],&p["metallicRoughnessTexture"],&j["occlusionTexture"],&j["emissiveTexture"]};
    for(int i=0;i<5;i++) if(slots[i]->has("index")) {
      need(field(*slots[i],"texCoord",0)==0,"only TEXCOORD_0 supported");
      auto image=field(root.list("textures").at(field(*slots[i],"index")),"source");
      need(image<out.images.size(),"texture source");m.textures[i]=int(image);
    }
    materials.push_back(m);
  }
  std::vector<std::vector<size_t>> meshes;
  for(auto& mesh:root.list("meshes")){
    meshes.emplace_back();
    for(auto& prim:mesh.list("primitives")){
      need(field(prim,"mode",4)==4,"only TRIANGLES supported");
      auto& a=prim["attributes"];auto pos=accessor(field(a,"POSITION"));need(pos.width==3,"POSITION shape");
      Primitive p;p.vertices.resize(pos.count);
      auto attr=[&](const char* key,unsigned width,auto member){
        if(!a.has(key)) return;
        auto src=accessor(field(a,key));bool colors=std::string_view(key)=="COLOR_0";
        need(src.count==pos.count && (src.width==width || (colors&&src.width==3)),"attribute shape");
        for(size_t i=0;i<src.count;i++){
          auto& dest=p.vertices[i].*member;
          for(size_t k=0;k<src.width;k++)dest[k]=float(src.get(i,k));
        }
      };
      attr("POSITION",3,&Vertex::position);attr("NORMAL",3,&Vertex::normal);attr("TANGENT",4,&Vertex::tangent);
      attr("TEXCOORD_0",2,&Vertex::uv);attr("COLOR_0",4,&Vertex::color);
      if(prim.has("indices")) {
        auto ix=accessor(field(prim,"indices"));need(ix.width==1 && ix.type!=5126 && !ix.normalized,"index accessor");
        p.indices.resize(ix.count);for(size_t i=0;i<ix.count;i++){p.indices[i]=uint32_t(ix.get(i,0));need(p.indices[i]<pos.count,"index outside vertices");}
      } else {p.indices.resize(pos.count);std::iota(p.indices.begin(),p.indices.end(),0);}
      need(p.indices.size()%3==0,"incomplete triangle");generateFrame(p,!a.has("NORMAL"),!a.has("TANGENT"));
      if(prim.has("material"))p.material=materials.at(field(prim,"material"));
      meshes.back().push_back(out.primitives.size());out.primitives.push_back(std::move(p));
    }
  }
  auto& nodes=root.list("nodes");std::vector<bool> active(nodes.size()),child(nodes.size()),visited(nodes.size());
  for(auto& node:nodes)for(auto& c:node.list("children")){auto i=index(c.as<double>());need(i<nodes.size() && !child[i],"multiple parents or invalid node");child[i]=true;}
  auto axis=yUp?instanceTransform({},{90,0,0,0},{1,1,1,0}):Matrix4{};
  std::function<void(size_t,Matrix4,unsigned)> visit=[&](size_t id,Matrix4 parent,unsigned depth){
    auto& node=nodes.at(id);need(!active[id] && !visited[id] && depth<128,"cyclic or repeated node");active[id]=visited[id]=true;
    Matrix4 local;
    if(node.has("matrix")){
      need(!node.has("translation")&&!node.has("rotation")&&!node.has("scale"),"mixed matrix and TRS");
      auto& a=node["matrix"].as<Json::Array>();need(a.size()==16,"node matrix");for(int i=0;i<16;i++)local[i/4][i%4]=float(a[i].as<double>());
    } else local=trs(vector(node,"translation",{}),vector(node,"rotation",{0,0,0,1},4),vector(node,"scale",{1,1,1,0}));
    auto model=parent*local;
    if(node.has("mesh"))for(auto part:meshes.at(field(node,"mesh")))out.parts.push_back({part,model});
    for(auto& c:node.list("children"))visit(index(c.as<double>()),model,depth+1);
    active[id]=false;
  };
  if(!root.list("scenes").empty())for(auto& n:root.list("scenes").at(field(root,"scene",0)).list("nodes"))visit(index(n.as<double>()),axis,0);
  else if(!nodes.empty()){for(size_t i=0;i<nodes.size();i++)if(!child[i])visit(i,axis,0);need(std::count(visited.begin(),visited.end(),false)==0,"cyclic hierarchy");}
  else for(auto& mesh:meshes)for(auto part:mesh)out.parts.push_back({part,axis});
  return out;
}
}
