#pragma once
#include "ray_device.h"
#include <array>
#include <vector>
namespace warvk::rt::core {
// One object-space indexed mesh per source primitive. Positions are float3, UV and
// vertex opacity follow the exact decoded vertex indices used by the producer.
struct MeshVertex { float x,y,z,alpha,u,v; };
struct IndexedMesh {
  std::vector<MeshVertex> vertices;
  std::vector<uint32_t> indices;
  // Optional secondary-hit data. Normals use octahedral SNORM16 pairs, colours
  // are linear vertex RGB in UNORM8. Empty for a visibility-only producer.
  std::vector<std::array<uint32_t,2>> hitAttributes;
  std::array<float,4> baseMetal{1,1,1,0};
  uint32_t texture=0;
  float baseAlpha=1, cutoff=.5f;
  bool masked=false, doubleSided=false;
};
struct AlphaView { VkImageView view; uint32_t width,height; std::vector<uint8_t> texels; };
struct PosedMesh { std::array<float,12> matrix; uint32_t mesh; std::array<float,4> tint{1,1,1,1}; };
struct IndexedSet {
  std::vector<IndexedMesh> meshes;
  std::vector<AlphaView> textures; // borrowed on this logical device, GENERAL through completion
};
}
