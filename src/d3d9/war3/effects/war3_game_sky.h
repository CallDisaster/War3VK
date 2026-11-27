#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace dxvk::war3::gamesky {
// A kind in the existing 16-byte DrawTag vocabulary. No object identity is
// needed. Older hosts ignore it and still draw the map's ordinary sky.
inline constexpr uint32_t SkyboxKind = 0x534b5930; // SKY0
inline constexpr uint16_t DrawTagSchema = 1;
inline constexpr std::array<uint32_t,4> SkyboxTag{0,0,SkyboxKind,0};
inline bool matches(uint16_t schema,const uint8_t* bytes,size_t size) {
  return schema==DrawTagSchema && size==sizeof(SkyboxTag) && std::memcmp(bytes,SkyboxTag.data(),size)==0;
}
// clouds: the cheap cloud-sea layer. volumetricClouds: the film's volumetric
// pass, experimental (edge-on it reads as a dark band at game cost).
struct Options { bool enabled=false, clouds=false, volumetric=false; };

inline Options readOptions(std::istream& in) {
  Options result;
  bool player=false;
  std::string line;
  auto trim=[](std::string_view s) {
    const auto start=s.find_first_not_of(" \r\t");
    return start==s.npos ? std::string_view{} : s.substr(start,s.find_last_not_of(" \r\t")-start+1);
  };
  while (std::getline(in,line)) {
    std::string_view row=line;
    if (row.substr(0,3)=="\xef\xbb\xbf") row.remove_prefix(3);
    row=trim(row);
    if (row.empty()) continue;
    if (row.front()=='[') { player=row=="[PlayerSettings]"; continue; }
    auto split=row.find('=');
    if (!player || split==row.npos) continue;
    const auto key=trim(row.substr(0,split)), value=trim(row.substr(split+1));
    if (key=="physicalSky.enabled") result.enabled=value=="1" || value=="true";
    if (key=="physicalSky.clouds") result.clouds=value=="1" || value=="true";
    if (key=="physicalSky.volumetricClouds") result.volumetric=value=="1" || value=="true";
  }
  return result;
}
inline Options load(const std::filesystem::path& ini) {
  std::ifstream file(ini,std::ios::binary);
  return readOptions(file);
}

// A map's cloud bank for the cloud sea (physicalSky.clouds), from its fog
// volumes (localFog.createBox), the one per-map channel the frozen front already
// carries. Only fog no other pass draws: a frame with the volumetric light keeps
// its fog volumes for that pass. A bank is an unrotated box at least
// 2*CloudBankMinHalf across and no taller than its smaller side; the largest
// wins. Its top is the sea, its density the cloud cover (the film's is 0.84),
// its edge feather the fade at its sides as a fraction of the smaller half side.
struct CloudBank { bool present=false; float x=0,y=0,halfX=0,halfY=0,top=0,cover=0,feather=0; };
inline constexpr float CloudBankMinHalf=2048.f;
template<class FogVolumes>
CloudBank cloudBank(const FogVolumes& fog,bool volumetricLight) {
  CloudBank bank;
  if (volumetricLight) return bank;
  float area=0.f;
  const uint32_t count=fog.count<fog.volumes.size()?fog.count:uint32_t(fog.volumes.size());
  for (uint32_t i=0;i<count;++i) {
    const auto& v=fog.volumes[i];
    const auto& h=v.halfSize;
    const auto& r=v.rotationDegrees;
    const float side=h[0]<h[1]?h[0]:h[1];
    if (v.shape!=1u || !v.active || r[0]!=0.f || r[1]!=0.f || r[2]!=0.f) continue;
    if (!(side>=CloudBankMinHalf) || !(h[2]>0.f) || h[2]>side || !(v.density>0.f)) continue;
    if (h[0]*h[1]<=area) continue;
    area=h[0]*h[1];
    bank={true,v.position[0],v.position[1],h[0],h[1],v.position[2]+h[2],
          v.density<1.f?v.density:1.f,v.edgeFeather<0.f?0.f:(v.edgeFeather>1.f?1.f:v.edgeFeather)};
  }
  return bank;
}
}
