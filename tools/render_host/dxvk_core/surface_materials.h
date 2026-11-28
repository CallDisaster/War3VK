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
// The worker also prepares every image for the GPU: full mip chains on the CPU
// and BC5 (two channels, one byte a pixel) for normal maps and for ORM maps
// without metal; an image named by several materials is decoded once. Uploads
// are spread over frames (UploadBudget a frame); a draw whose images are not
// on the GPU yet stays the game's for that frame.
//
// A material's detail maps tile in world space along the three world axes
// (triplanar) and are mixed over its own maps; they use the host's own
// repeating, anisotropic sampler on texture stage 7, which 1.27a never uses.
// A detail colour map is kept as its brightness alone (BC4): its variation
// around its own mean scales the game's colour, so close-ups gain grain
// from the host's memory instead of larger textures in the game's.
//
// Layered detail (a splat line): up to four detail sets mixed by an RGBA
// weight mask in the model's texture coordinates, drawn by a second
// fragment shader (WARVK_MATERIAL_SPLAT) so the single-detail one keeps its
// registers. Each set tiles at its own scale; a pixel reads only the sets
// and projection axes that weigh in. The mask stays BGRA8 (linear).
//
// The ambient light follows the mapped normal against the surface's own:
// bumps that face the sky are lighter, those that face the ground darker,
// so a normal map shows in the shade too (WARVK_MATERIALS_HEMI=0..2, default
// 1; 0 is the ambient of the surface's own normal).
//
// WARVK_MATERIALS_VIEW=1..5 shows the normal, roughness, metalness, occlusion
// or base colour instead of the lit colour; 6 the layered detail's sets by
// weight, each set in a colour of its own (the same on every type; black:
// no set, grey: a single-detail type).

#include "../../../src/dxvk/dxvk_context.h"
#include "../../../src/dxvk/dxvk_device.h"
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <future>
#include <string>
#include <vector>

namespace warvk::host::dxvkcore {

class SurfaceMaterials {
  template<class T> using Rc = dxvk::Rc<T>;
public:
  static constexpr uint64_t UploadBudget = 16ull << 20; // bytes a frame (at least one image)

  struct Stats {
    uint64_t draws = 0, layeredDraws = 0, refused = 0, waiting = 0, loads = 0, failedLoads = 0;
    uint64_t gpuBytes = 0, uploadFrames = 0;
    uint32_t materials = 0, layered = 0, detailSets = 0, images = 0, compressed = 0, luminance = 0, waterTypes = 0;
    uint64_t waterDraws = 0, hiddenGround = 0;
    double decodeMs = 0, uploadMs = 0, worstFrameUploadMs = 0;
    // GPU time of the material draws of every 32nd frame (each draw between
    // two timestamps, so the draws run one after another: compare like with like).
    uint64_t gpuSamples = 0, gpuDraws = 0, gpuLayeredDraws = 0;
    double gpuTotalUs = 0, gpuMaxUs = 0, gpuLayeredUs = 0;
  };
  ~SurfaceMaterials();
  // Each frame, before the world: a new upload budget; the timing of an
  // earlier sampled frame once the GPU has completed `completed`.
  void beginFrame(const Rc<dxvk::DxvkDevice>& device, uint64_t completed);
  // Around the draw of a bound material (bind() returned true).
  void beginTiming(const Rc<dxvk::DxvkDevice>& device, const Rc<dxvk::DxvkCommandList>& list, uint64_t submission);
  void endTiming(const Rc<dxvk::DxvkCommandList>& list);
  // A tagged draw. True: the material's shaders and resources are bound and
  // the caller draws. False: nothing was bound.
  bool bind(const Rc<dxvk::DxvkDevice>& device, const Rc<dxvk::DxvkContext>& ctx, DWORD gamePid,
            uint64_t tag, const Rc<dxvk::DxvkShader>& stockVS, const Rc<dxvk::DxvkShader>& stockFS);
  // A tagged draw whose type the map marks `shader = water`: the caller draws
  // it as WarVK's water. False until the map's materials are read.
  bool water(const Rc<dxvk::DxvkDevice>& device, DWORD gamePid, uint64_t tag);
  // A game ground draw the map hides (terrain.setHidden), counted for the report.
  void skippedGround() { ++m_stats.hiddenGround; }
  // After the draw's texture stages are bound: the detail sampler on stage 7.
  void bindSamplers(const Rc<dxvk::DxvkDevice>& device, const Rc<dxvk::DxvkContext>& ctx, uint32_t stage7Slot);
  const Stats& stats() const { return m_stats; }

  struct Image { uint32_t width = 0, height = 0; std::vector<uint8_t> bgra; };
  // An image ready for the GPU: every mip level, tightly packed, level 0 first.
  struct Prepared {
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0, height = 0, levels = 0;
    std::vector<uint8_t> data;
    std::vector<size_t> offsets; // per level
  };
  enum class Use { Normal, Orm, Albedo, Mask };
  static constexpr uint32_t NoImage = ~0u;
  // Image slots after the uniform: the type's normal and ORM maps, the
  // (first) detail set's normal, ORM and colour maps; a layered material
  // adds its mask and the other three sets' maps.
  static constexpr uint32_t PlainSlots = 5, LayeredSlots = 15;
  static constexpr uint32_t ConstantFloats = 52;
  struct Decoded {
    uint32_t index = 0;
    uint32_t images[LayeredSlots]; // into Batch::images
    float constants[ConstantFloats] = {};
    bool water = false, layered = false;
    Decoded() { std::fill(std::begin(images), std::end(images), NoImage); }
  };
  struct Batch {
    std::vector<Decoded> materials;
    std::vector<Prepared> images;
    std::string error;
    double decodeMs = 0;
    uint32_t detailSets = 0;    // used by layered materials
  };

private:
  struct Entry {
    uint32_t images[LayeredSlots];
    Rc<dxvk::DxvkBuffer> constants;
    bool valid = false, detail = false, water = false, layered = false;
    Entry() { std::fill(std::begin(images), std::end(images), NoImage); }
  };
  // The generation's materials: starts reading a new map's folder; true once read.
  bool loaded(const Rc<dxvk::DxvkDevice>& device, DWORD gamePid, uint32_t generation);
  void adopt(const Rc<dxvk::DxvkDevice>& device, Batch& batch);
  bool resident(const Rc<dxvk::DxvkDevice>& device, const Rc<dxvk::DxvkContext>& ctx, const Entry& e);
  void report();
  uint32_t m_generation = 0;   // the generation the entries belong to
  bool m_ready = false;
  std::future<Batch> m_pending;
  std::vector<Entry> m_entries;
  std::vector<Prepared> m_cpu;                    // freed once on the GPU
  std::vector<Rc<dxvk::DxvkImageView>> m_views;   // by image
  Rc<dxvk::DxvkImageView> m_flat;                 // stands in for a missing image
  Rc<dxvk::DxvkSampler> m_detailSampler;
  bool m_boundDetail = false, m_boundLayered = false;
  // Draw timing (as WaterInPlace's): a query pool of begin/end pairs.
  static constexpr uint32_t MaxTimedDraws = 2048;
  struct Timestamps : dxvk::RcObject {
    explicit Timestamps(const Rc<dxvk::DxvkDevice>& device);
    ~Timestamps();
    Rc<dxvk::vk::DeviceFn> vk;
    VkQueryPool pool = VK_NULL_HANDLE;
  };
  void collectTiming(uint64_t completed);
  Rc<Timestamps> m_timestamps;
  std::vector<uint8_t> m_timedLayered;          // by timed draw
  uint32_t m_stampCount = 0;
  uint64_t m_frames = 0, m_submission = 0, m_tickMask = 0;
  double m_periodUs = 0;
  bool m_clockChecked = false, m_sampleFrame = false, m_sampling = false, m_partial = false;
  uint64_t m_frameBytes = 0;
  double m_frameUploadMs = 0;
  Rc<dxvk::DxvkShader> m_vs, m_fs, m_fsLayered;
  Stats m_stats;
  uint64_t m_reported = 0;
};

// Exposed for tests: TGA (uncompressed or run-length, 24/32 bit) to BGRA.
bool DecodeTga(const std::vector<uint8_t>& file, SurfaceMaterials::Image& out);
// Exposed for tests: an image's mip chain, BC5 when the use allows it
// (normal maps; ORM maps whose blue channel is empty), the brightness alone
// as BC4 for colour maps, else BGRA8.
SurfaceMaterials::Prepared PrepareImage(const SurfaceMaterials::Image& image, SurfaceMaterials::Use use);
// Exposed for tests: one BC4 block (16 values, row-major) and its decoding.
void EncodeBc4(const uint8_t values[16], uint8_t out[8]);
void DecodeBc4(const uint8_t block[8], uint8_t values[16]);

}
