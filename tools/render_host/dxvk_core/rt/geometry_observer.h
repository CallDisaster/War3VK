#pragma once
#include "world_locations.h"
#include "../../../../src/d3d9/war3/effects/war3_effect_scene.h"
#include <filesystem>
#include <fstream>

namespace warvk::rt {
namespace scene = dxvk::war3::effects::scene;
using Backend = host::dxvkcore::D3D9Backend;
class GeometryObserver {
  struct Count {
    uint64_t draws=0, tris=0, vertices=0, vbBytes=0, ibBytes=0;
    void add(const Backend::DrawState& draw, uint32_t elements);
    void subtract(const Count& c);
    void write(std::ostream& out) const;
  };
  struct Version { uint64_t revision=0, firstFrame=0; bool changed=false; };
  struct Subject {
    // An authored, isolated fixed-function origin can identify unannotated
    // draws. A unique rawcode can identify tagged objects away from that origin.
    double x,y,radius;
    uint32_t rawcode;
    uint64_t originDraws=0, tagged=0, accepted=0, triangles=0;
  };
  std::array<Version,Backend::BufferSlots+1> slots{};
  std::array<Count,4> materialStates{}; // bit 0 alpha test, bit 1 blending
  std::array<uint8_t,Backend::MaxDrawBatch> replayMaterial{};
  unsigned batchDraws=0;
  uint64_t annotatedMaterial=0, materialDisagreements=0;
  std::array<Count,4> dynamic{}; // bits 0 VB, 1 IB
  std::array<Count,3> vbHistory{}, ibHistory{}; // new/changed/seen on an earlier frame
  std::array<Count,6> tagged{}, admitted{};
  std::array<Count,5> outcomes{}; // accepted, dynamic buffer, layout, range, water
  std::vector<Subject> subjects;
  std::ofstream out;
  uint64_t sequence=0, map=0, device=0, geometryRefs=0, bonesRefs=0, unknownPosition=0, nonTriangles=0;
  bool active=false, collecting=false;
  uint64_t commandBytes=0, lastBytes=0, lastHostCpu=0, lastFrontCpu=0, lastTick=0;
  unsigned history(uint32_t slot,uint64_t revision);
public:
  HANDLE peer=nullptr; // borrowed authenticated peer, sampled only on opt-in
  void command(uint32_t payload) { commandBytes+=host::d9::HeaderBytes+payload; }
  WorldLocations locations;
  std::unique_ptr<BlockerWitness> witness;
  bool inWorld() const { return collecting; }
  void endWorld() { collecting=false; }
  static std::unique_ptr<GeometryObserver> open();
  explicit GeometryObserver(const std::filesystem::path& path);
  void begin(uint64_t mapEpoch,uint64_t deviceEpoch);
  void abandon();
  void draw(const Backend::DrawState& state,uint32_t elements,bool mask,
            bool dynamicVB,bool dynamicIB,uint64_t vbRevision,uint64_t ibRevision,const float* origin,bool first=true);
  void content(uint16_t schema);
  void caster(const scene::ShadowCaster& record,const Backend::DrawState& state,unsigned refusal,unsigned index,std::optional<bool> hasAlpha={});
  void finish(uint64_t serial,uint64_t present,uint32_t width,uint32_t height,const scene::FramePacket& frame,
              const scene::ShadowPacket& shadow,const host::dxvkcore::ShadowOutcome& result);
};
}
