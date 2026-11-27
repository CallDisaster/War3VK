#include "gltf_loader.h"
#include <cmath>
namespace warvk::cinema {
Model proceduralModel() {
  Model m;
  // Texture-space relief on the column is deliberately asymmetric for the normal-map A/B.
  Pixels normal{64,64,std::vector<uint8_t>(64*64*4)};
  Pixels leaves=normal;
  for(unsigned y=0;y<64;y++)for(unsigned x=0;x<64;x++){
    auto i=(y*64+x)*4; float u=(x+.5f)/64,v=(y+.5f)/64;
    float nx=.55f*std::sin(u*37.699f+.6f*std::cos(v*25.133f)),ny=.34f*std::sin(v*25.133f);
    normal.bgra[i]=uint8_t(127.5f*(1+std::sqrt(1-nx*nx-ny*ny)));normal.bgra[i+1]=uint8_t(127.5f*(1+ny));
    normal.bgra[i+2]=uint8_t(127.5f*(1+nx));normal.bgra[i+3]=255;
    float edge=(1-v)*(.68f+.28f*std::cos(v*23));
    leaves.bgra[i]=32;leaves.bgra[i+1]=uint8_t(90+60*v);leaves.bgra[i+2]=uint8_t(56+35*v);
    leaves.bgra[i+3]=std::abs(2*u-1)<edge?255:0;
  }
  m.images={std::move(normal),std::move(leaves)};
  for(unsigned shape=0;shape<2;shape++){
    Primitive p;unsigned slices=shape?40:24,rings=shape?24:6;
    for(unsigned y=0;y<=rings;y++)for(unsigned x=0;x<=slices;x++){
      float u=float(x)/slices,v=float(y)/rings,a=6.2831853f*u,b=3.14159265f*v;
      float radius=shape?std::sin(b)*82.f:(y==0||y==rings?56.f:46.f);
      Vertex t;t.position[0]=(shape?120.f:-120.f)+radius*std::cos(a);t.position[1]=radius*std::sin(a);
      t.position[2]=shape?88.f-82.f*std::cos(b):240.f*v;
      t.normal[0]=std::cos(a)*(shape?std::sin(b):1.f);t.normal[1]=std::sin(a)*(shape?std::sin(b):1.f);
      t.normal[2]=shape?-std::cos(b):0; t.uv[0]=u;t.uv[1]=v;p.vertices.push_back(t);
      if(x<slices&&y<rings){uint32_t i=y*(slices+1)+x;p.indices.insert(p.indices.end(),{i,i+1,i+slices+1,i+1,i+slices+2,i+slices+1});}
    }
    p.material.base=shape?Vector4{1,.64f,.18f,1}:Vector4{.46f,.43f,.39f,1};
    p.material.metallic=shape?.92f:.04f;p.material.roughness=shape?.21f:.65f;p.material.textures[1]=shape?-1:0;
    generateFrame(p,false,true);m.parts.push_back({m.primitives.size(),{}});m.primitives.push_back(std::move(p));
  }
  Primitive foliage;
  for(int k=0;k<4;k++) {
    float a=k*.78539816f;
    for(int i=0;i<4;i++){
      float x=(i&1)?80.f:-80.f;Vertex v;v.position[0]=325+x*std::cos(a);v.position[1]=105+x*std::sin(a);
      v.position[2]=(i&2)?235:0;v.uv[0]=float(i&1);v.uv[1]=float((i>>1)&1);foliage.vertices.push_back(v);
    }
    uint32_t n=k*4;foliage.indices.insert(foliage.indices.end(),{n,n+1,n+2,n+1,n+3,n+2});
  }
  foliage.material.alpha=Material::Mask;foliage.material.textures[0]=1;foliage.material.metallic=0;foliage.material.doubleSided=true;
  generateFrame(foliage,true,true);m.parts.push_back({m.primitives.size(),{}});m.primitives.push_back(std::move(foliage));
  return m;
}
}
