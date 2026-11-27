#pragma once
#include "nextgen_config.h"
#include "wic_image_io.h"
namespace warvk::cinema {
struct Vertex {
  float position[3]{}, normal[3]{}, tangent[4]{}, uv[2]{}, color[4]{1,1,1,1};
};
static_assert(sizeof(Vertex)==64 && offsetof(Vertex,normal)==12 && offsetof(Vertex,tangent)==24 &&
              offsetof(Vertex,uv)==40 && offsetof(Vertex,color)==48);
struct Material {
  Vector4 base{1,1,1,1}, emissive{0,0,0,0};
  float metallic=1, roughness=1, normalScale=1, occlusion=1, cutoff=.5f;
  int textures[5]{-1,-1,-1,-1,-1}; // base, normal, metallic-roughness, occlusion, emissive
  enum Alpha { Opaque, Mask, Blend } alpha=Opaque;
  bool doubleSided=false;
};
struct Primitive {std::vector<Vertex> vertices; std::vector<uint32_t> indices; Material material;};
struct Model {
  struct Part {size_t primitive; Matrix4 transform;};
  std::vector<Primitive> primitives;
  std::vector<Part> parts;
  std::vector<Pixels> images;
};
Model loadGltf(const std::vector<uint8_t>& file,const fs::path& directory,bool yUp);
void generateFrame(Primitive& p,bool normals,bool tangents);
Matrix4 instanceTransform(Vector4 position,Vector4 rotationDeg,Vector4 scale);
Model proceduralModel();
}
