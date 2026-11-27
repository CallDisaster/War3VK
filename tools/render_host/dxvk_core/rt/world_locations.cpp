#include "world_locations.h"
#include <algorithm>
#include <cstring>
#include <cmath>
namespace warvk::rt {
namespace {
using Draw=host::dxvkcore::D3D9Backend::DrawState;
scene::CasterLocalBounds localBounds(const Draw& s,uint32_t elements,const D3DVERTEXELEMENT9* decl,unsigned count,
    const uint8_t* vb,uint32_t initialized,const std::vector<uint8_t>* ib,
    uint64_t vbRevision,uint64_t ibRevision,scene::CasterBoundsCache& cache) {
  if (!vb || !elements || !s.stride || !s.numVertices) return {};
  auto end=decl+count;
  auto pos=std::find_if(decl,end,[](auto& e){return !e.Stream && e.Type==D3DDECLTYPE_FLOAT3 &&
      e.Usage==D3DDECLUSAGE_POSITION && !e.UsageIndex;});
  if (pos==end || pos->Offset+12u>s.stride) return {};
  int64_t first=s.startIndex;
  uint32_t vertices=elements,minimum=0;
  const uint8_t* indices=nullptr;
  if (ib) {
    if ((uint64_t(s.startIndex)+elements)*2>ib->size()) return {};
    indices=ib->data()+uint64_t(s.startIndex)*2;
    minimum=s.minVertexIndex; first=int64_t(s.baseVertexIndex)+minimum; vertices=s.numVertices;
    if (!scene::CasterVerticesReadable(initialized,s.streamOffset,first,vertices,s.stride,pos->Offset+12u)) {
      // Legal negative bases and padded declared ranges can still fetch a valid subset.
      scene::CasterIndexSpan span;
      for (uint32_t i=0;i<elements;++i) {
        uint16_t idx; std::memcpy(&idx,indices+size_t(2)*i,2); span.include(idx);
      }
      minimum=span.min; first=int64_t(s.baseVertexIndex)+minimum;
      vertices=uint32_t(span.max)-minimum+1;
    }
  }
  if (first<0 || uint64_t(first)+vertices>UINT32_MAX) return {};
  uint64_t offset=uint64_t(s.streamOffset)+uint64_t(first)*s.stride+pos->Offset;
  if (offset>initialized || uint64_t(vertices-1)*s.stride+12>initialized-offset) return {};
  scene::CasterSliceKey vertex{vbRevision,offset,s.vertexBuffer,vertices,s.stride,pos->Offset};
  scene::CasterSliceKey index{ibRevision,uint64_t(s.startIndex)*2,s.indexBuffer,elements,2};
  return cache.get(vertex,index,vb+offset,indices,minimum);
}
void project(WorldLocations::Record& r,const scene::CasterLocalBounds& local,const float* matrix,uint32_t originFlag) {
  if (!matrix) return;
  std::array<float,16> world;
  std::memcpy(world.data(),matrix,sizeof(world));
  if (!scene::CasterAffineMatrix(world)) return;
  std::copy_n(world.data()+12,3,r.origin.begin());
  r.flags|=originFlag;
  if (scene::CasterWorldBounds(local,world,r.box)) r.flags|=2;
}
template<typename T> void word(std::ostream& out,T v) { out.write(reinterpret_cast<const char*>(&v),sizeof(v)); }
}
WorldLocations::WorldLocations(const std::filesystem::path& path) {
  if (std::filesystem::exists(path)) throw std::runtime_error("geometry location file exists");
  out.open(path,std::ios::binary); out.exceptions(std::ios::failbit|std::ios::badbit);
  out.write("WVKLOC01",8);
}
void WorldLocations::begin(bool newEpoch) {
  if (newEpoch) boundsCache={};
  rows.clear(); batchStart=0;
}
void WorldLocations::append(bool first,const Draw& d,uint32_t elements,uint32_t material,
    const D3DVERTEXELEMENT9* decl,unsigned count,const float* world,bool screen,const uint8_t* vb,
    uint32_t prefix,const std::vector<uint8_t>* ib,uint64_t vbRevision,uint64_t ibRevision) {
  if (first) batchStart=rows.size();
  auto& cache=boundsCache[(d.vertexBuffer*31u+d.startIndex+d.streamOffset)%boundsCache.size()];
  const auto local=world && !screen ? localBounds(d,elements,decl,count,vb,prefix,ib,vbRevision,ibRevision,cache)
                                    : scene::CasterLocalBounds{};
  auto& r=rows.emplace_back();
  r.material=material; r.triangles=d.primitiveType>=D3DPT_TRIANGLELIST && d.primitiveType<=D3DPT_TRIANGLEFAN ? d.primitiveCount : 0;
  if (d.vertexShader) r.flags|=16;
  if (screen) r.flags|=32;
  project(r,local,world,1);
}
void WorldLocations::tag(unsigned index,const scene::ShadowCaster& c,unsigned kind,unsigned outcome,unsigned bits) {
  auto& r=rows.at(batchStart+index);
  if(bits!=UINT32_MAX) r.material=bits>=2?2:bits;
  r.rawcode=c.rawcode; r.object=c.objectHandle; r.part=c.part;
  r.kind=kind; r.outcome=outcome; r.boundsSource=c.boundsProvenance; r.boundsAge=c.boundsAge;
  if (!(r.flags&1)) project(r,{},c.world.data(),4);
  if (!(r.flags&2) && c.boundsRadius>0 && std::isfinite(c.boundsRadius)) {
    for (unsigned j=0;j<3;++j) {
      r.box[j]=c.boundsCenter[j]-c.boundsRadius; r.box[3+j]=c.boundsCenter[j]+c.boundsRadius;
    }
    if (std::all_of(r.box.begin(),r.box.end(),[](float v){return std::isfinite(v);})) r.flags|=8;
  }
}
void WorldLocations::finish(uint64_t map,uint64_t device,uint64_t frame) {
  word(out,map); word(out,device); word(out,frame); word(out,uint32_t(rows.size()));
  // Unchanged spans retain the previous frame's rows at the same ordinal.
  // The reader expands every ordinal before applying a map/object match.
  auto same=[&](size_t i){return i<previous.size() && std::memcmp(&rows[i],&previous[i],sizeof(Record))==0;};
  for (size_t i=0;i<rows.size();) {
    bool copy=same(i); size_t end=i+1;
    while (end<rows.size() && same(end)==copy && end-i<0x7fffffffu) ++end;
    word(out,uint32_t(end-i)|(copy?0x80000000u:0u));
    if (!copy) out.write(reinterpret_cast<const char*>(rows.data()+i),(end-i)*sizeof(Record));
    i=end;
  }
  previous.swap(rows);
  if ((frame&63)==0) out.flush();
}
}
