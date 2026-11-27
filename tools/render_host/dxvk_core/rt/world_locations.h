#pragma once
#include "blocker_witness.h"
#include <fstream>
namespace warvk::rt {
namespace scene = dxvk::war3::effects::scene;
class WorldLocations {
  using Backend=host::dxvkcore::D3D9Backend;
public:
  struct Record {
    // Little endian. Bits 0..5: FF origin, CPU box, caster origin, annotated
    // sphere box, programmable VS, pretransformed vertex. (0,0,0) is valid.
    uint32_t flags=0,rawcode=0,object=0,part=0,triangles=0,material=0,kind=UINT32_MAX,
             outcome=UINT32_MAX,boundsSource=0,boundsAge=UINT32_MAX;
    std::array<float,3> origin{};
    scene::CasterBox box{};
  };
  static_assert(sizeof(Record)==76);
  VertexMirror vertices;
  explicit WorldLocations(const std::filesystem::path& path);
  void begin(bool newEpoch);
  void append(bool first,const Backend::DrawState& draw,uint32_t elements,uint32_t material,
              const D3DVERTEXELEMENT9* decl,unsigned count,const float* world,bool screen,
              const uint8_t* vb,uint32_t prefix,const std::vector<uint8_t>* ib, uint64_t vbRevision=0,uint64_t ibRevision=0);
  void tag(unsigned index,const scene::ShadowCaster& caster,unsigned kind,unsigned outcome,unsigned bits=UINT32_MAX);
  size_t count() const { return rows.size(); }
  void finish(uint64_t map,uint64_t device,uint64_t frame);
private:
  std::ofstream out;
  std::vector<Record> rows,previous;
  std::array<scene::CasterBoundsCache,128> boundsCache{};
  // Only the latest batch may receive an annotation, before the next upload.
  // The batch ordinal is the index used by the validated annotation decoder.
  size_t batchStart=0;
};
}
