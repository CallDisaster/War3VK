#pragma once

#include "../../../src/d3d9/war3/platform/war3_occlusion_block.h"
#include "../../../src/d3d9/d3d9_war3_scene.h"
#include "../../../src/dxvk/dxvk_device.h"

#include <array>
#include <vector>

namespace warvk::host::dxvkcore {

// The game asks which of its objects the last picture hides. This pass
// reduces the world's depth to a small grid and hands it over a few frames
// later, when the GPU is done with it; nothing waits for it.
class OcclusionDepth {
public:
  struct Facts {
    uint32_t gameFrame = 0;
    std::array<float, 3> light{0.0f, 0.0f, -1.0f};
    bool mirror = false;
    float mirrorHeight = 0.0f;
    dxvk::Rc<dxvk::DxvkImageView> mirrorDepth; // this frame's, when it was drawn
  };

  OcclusionDepth(const dxvk::Rc<dxvk::DxvkDevice>& device, uint32_t gamePid) : m_device(device), m_gamePid(gamePid) { }
  ~OcclusionDepth();

  bool wanted();

  // A scene, from here to its record(). What is seen through writes its depth
  // all the same, and what stands behind it shows: its place hides nothing.
  void beginScene();
  bool collecting() const { return m_collecting; }
  void seeThrough(const occlusion::Box& box);
  void unknown() { m_unknown = true; } // no answer from this frame

  // `depth` is the frame's depth, readable by compute shaders, as an array.
  void record(const dxvk::Rc<dxvk::DxvkCommandList>& list, const dxvk::Rc<dxvk::DxvkImageView>& depth,
      const dxvk::War3WorldCameraState& camera, const Facts& facts);
  // The same from the depth the frame was drawn with, through a copy.
  void recordAttachment(const dxvk::Rc<dxvk::DxvkCommandList>& list, const dxvk::Rc<dxvk::DxvkImageView>& depth,
      const dxvk::War3WorldCameraState& camera, const Facts& facts);
  // Hands over the newest grid the GPU has finished.
  void publish();

private:
  struct Slot {
    dxvk::Rc<dxvk::DxvkBuffer> buffer;
    occlusion::Picture picture;
    std::vector<occlusion::Cells> open, openWater; // where something is seen through
    uint64_t order = 0;
    bool pending = false;
  };
  bool prepare();
  bool copyDepth(const dxvk::Rc<dxvk::DxvkCommandList>& list, const dxvk::Rc<dxvk::DxvkImageView>& depth);

  dxvk::Rc<dxvk::DxvkDevice> m_device;
  uint32_t m_gamePid = 0;
  occlusion::Writer m_writer;
  const dxvk::DxvkPipelineLayout* m_layout = nullptr;
  VkPipeline m_pipeline = VK_NULL_HANDLE;
  bool m_failed = false;
  std::array<Slot, 4> m_slots;
  uint64_t m_order = 0;
  uint32_t m_openTries = 0;
  dxvk::Rc<dxvk::DxvkImageView> m_copy;
  std::vector<occlusion::Box> m_seenThrough;
  bool m_collecting = false, m_unknown = false;
  uint32_t m_lastFrame = 0; // the game's, of the last camera
};

} // namespace warvk::host::dxvkcore
