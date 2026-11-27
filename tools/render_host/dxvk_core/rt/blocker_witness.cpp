#include "blocker_witness.h"
#include <algorithm>
#include <cmath>

namespace warvk::rt {
BlockerWitness::BlockerWitness(const cinema::Json& triangle) {
  const auto& points=triangle.as<cinema::Json::Array>();
  if (points.size()!=3) throw std::runtime_error("witness needs three world positions");
  for (size_t i=0;i<3;++i) {
    const auto& p=points[i].as<cinema::Json::Array>();
    if (p.size()!=3) throw std::runtime_error("invalid world point");
    for (unsigned j=0;j<3;++j) expected[i][j]=float(p[j].as<double>());
  }
}
const uint8_t* VertexMirror::data(uint32_t slot,uint32_t initialized) const {
  const auto& bytes=staticBytes.at(slot);
  return !bytes.empty() && bytes.size()>=initialized && !unavailable.at(slot) ? bytes.data() : nullptr;
}
void VertexMirror::upload(uint32_t slot,uint32_t size,uint32_t offset,const uint8_t* data,uint32_t count) {
  auto& bytes=staticBytes.at(slot);
  if (offset>size || count>size-offset) throw std::invalid_argument("witness upload range");
  if (!bytes.empty() && bytes.size()!=size) erase(slot);
  if (unavailable.at(slot)) return;
  if (bytes.empty()) {
    if (offset || size > (64u<<20)-allocated) { unavailable[slot]=true; return; }
    bytes.resize(size);
    allocated+=size;
  }
  std::memcpy(bytes.data()+offset,data,count);
}
void VertexMirror::erase(uint32_t slot) {
  auto& bytes=staticBytes.at(slot);
  allocated-=bytes.size();
  unavailable.at(slot)=false;
  std::vector<uint8_t>().swap(bytes);
}
BlockerWitness::Match BlockerWitness::inspect(const Backend::DrawState& d,const D3DVERTEXELEMENT9* decl,unsigned count,
    const float* world,const uint8_t* dynamicVB,uint32_t initialized,const std::vector<uint8_t>* indices) const {
  if (d.primitiveType<D3DPT_TRIANGLELIST || d.primitiveType>D3DPT_TRIANGLEFAN) return Match::Different;
  if (d.primitiveCount>65536) return Match::Unknown;
  if (!world) return Match::Unknown;
  const uint8_t* vb=dynamicVB;
  if (!vb) return Match::Unknown;
  const auto* pos=std::find_if(decl,decl+count,[](auto& e){
    return e.Stream==0 && e.Usage==D3DDECLUSAGE_POSITION && !e.UsageIndex && e.Type==D3DDECLTYPE_FLOAT3;
  });
  if (pos==decl+count) return Match::Unknown;
  // The game may merge the calibrated geoset with another draw. Check the
  // actual indexed topology before treating a missing match as evidence.
  auto corner=[&](uint32_t element) -> int {
    int64_t vertex=int64_t(d.startIndex)+element;
    if (indices) {
      uint16_t index;
      if ((vertex+1)*2>int64_t(indices->size())) return -1;
      std::memcpy(&index,indices->data()+vertex*2,2);
      vertex=int64_t(d.baseVertexIndex)+index;
    }
    if (vertex<0) return -1;
    const auto offset=uint64_t(d.streamOffset)+uint64_t(vertex)*d.stride+pos->Offset;
    if (offset+12>initialized) return -1;
    float p[3];
    std::memcpy(p,vb+offset,12);
    Point q{};
    for (unsigned k=0;k<3;++k) q[k]=p[0]*world[k]+p[1]*world[4+k]+p[2]*world[8+k]+world[12+k];
    for (unsigned k=0;k<3;++k)
      if (std::abs(expected[k][0]-q[0])<=.125f && std::abs(expected[k][1]-q[1])<=.125f &&
          std::abs(expected[k][2]-q[2])<=.125f) return 1<<k;
    return 0;
  };
  bool unknown=false;
  for (uint32_t t=0;t<d.primitiveCount;++t) {
    const bool list=d.primitiveType==D3DPT_TRIANGLELIST;
    const uint32_t base=list?3*t:t;
    int a=corner(d.primitiveType==D3DPT_TRIANGLEFAN?0:base);
    if (!a) continue;
    int b=corner(base+1), c=corner(base+2);
    if (a<0 || b<0 || c<0) unknown=true;
    else if ((a|b|c)==7) return Match::Equal;
  }
  return unknown ? Match::Unknown : Match::Different;
}
}
