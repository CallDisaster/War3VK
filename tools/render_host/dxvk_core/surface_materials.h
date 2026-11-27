#pragma once

// Map-authored surface materials on the game's own draws
// (src/d3d9/war3/effects/war3_surface_materials.h). The game side copies a
// map's images and a manifest into <evidence folder>\Materials\<pid>_<generation>
// and tags each draw of a listed object type with (generation, index). The
// first tag of a generation starts decoding its images on a worker thread;
// until they are on the GPU, and for anything this pass cannot shade, the draw
// stays the game's. A shaded draw keeps every state of the original draw and
// replaces its two fixed-function stages with the material's
// (war3_surface_material*.in): the same texture stages, fog and alpha test,
// lit per pixel through the normal map with a GGX highlight.
//
// WARVK_MATERIALS_VIEW=1..5 shows the normal, roughness, metalness, occlusion
// or base colour instead of the lit colour.

#include "../../../src/dxvk/dxvk_context.h"
#include "../../../src/dxvk/dxvk_device.h"
#include <windows.h>
#include <cstdint>
#include <future>
#include <string>
#include <vector>

namespace warvk::host::dxvkcore {

class SurfaceMaterials {
  template<class T> using Rc = dxvk::Rc<T>;
public:
  struct Stats {
    uint64_t draws = 0, refused = 0, waiting = 0, loads = 0, failedLoads = 0;
    uint32_t materials = 0, images = 0;
    double decodeMs = 0, uploadMs = 0;
  };
  ~SurfaceMaterials();
  // A tagged draw. True: the material's shaders and resources are bound and
  // the caller draws. False: nothing was bound.
  bool bind(const Rc<dxvk::DxvkDevice>& device, const Rc<dxvk::DxvkContext>& ctx, DWORD gamePid,
            uint64_t tag, const Rc<dxvk::DxvkShader>& stockVS, const Rc<dxvk::DxvkShader>& stockFS);
  const Stats& stats() const { return m_stats; }

  struct Image { uint32_t width = 0, height = 0; std::vector<uint8_t> bgra; };
  struct Decoded {
    uint32_t index = 0;
    Image normal, orm;
    float constants[12] = {};
  };
  struct Batch { std::vector<Decoded> materials; std::string error; double decodeMs = 0; };

private:
  struct Entry {
    Rc<dxvk::DxvkImageView> normal, orm;
    Rc<dxvk::DxvkBuffer> constants;
    bool valid = false;
  };
  void upload(const Rc<dxvk::DxvkDevice>& device, const Rc<dxvk::DxvkContext>& ctx, Batch& batch);
  void report();
  uint32_t m_generation = 0;   // the generation the entries belong to
  bool m_ready = false;
  std::future<Batch> m_pending;
  std::vector<Entry> m_entries;
  Rc<dxvk::DxvkShader> m_vs, m_fs;
  Stats m_stats;
  uint64_t m_reported = 0;
};

// Exposed for tests: TGA (uncompressed or run-length, 24/32 bit) to BGRA.
bool DecodeTga(const std::vector<uint8_t>& file, SurfaceMaterials::Image& out);

}
