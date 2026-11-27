#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace warvk::rt::core {
// Triangle-list vertices in object space. UV and position share the same
// vertex identity. Stage B accepts one mesh, instanced with affine transforms.
struct Vertex {
  float x, y, z, padding;
  float u, v, reserved[2];
};
struct Material {
  uint32_t alpha2x2; // four unsigned normalized bytes, row-major, nearest clamp
  float cutoff;
  uint32_t masked;
  uint32_t padding = 0;
};
struct Instance {
  std::array<float,12> objectToWorld; // three affine rows, translation in column 3
  Material material;
};
struct Ray {
  std::array<float,4> originMin;
  std::array<float,4> directionMax;
};
struct Hit {
  int32_t instance, primitive;
  uint32_t candidates;
  float distance;
};
struct Scene {
  std::vector<Vertex> vertices;
  std::vector<Instance> instances;
};
void validateScene(const Scene& scene, const std::vector<Ray>& rays);
}
