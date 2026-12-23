#pragma once

#include "../../../src/d3d9/war3/render/war3_water_mirror.h"
#include "../../../src/dxvk/dxvk_context.h"
#include "../../../src/dxvk/dxvk_device.h"
#include <d3d9.h>

namespace warvk::host::dxvkcore {

// The picture of the models above the water as the still water reflects them:
// half the size of the game's target, seen by the game's own camera with the
// world mirrored at the water. A point of the water therefore shows what lies
// at its own place in the picture. Colour is premultiplied; alpha is what the
// water itself keeps (1 where no model is), so a filter blends both alike.
class WaterMirror {
  template<class T> using Rc = dxvk::Rc<T>;
public:
  dxvk::war3::render::WaterMirrorPlane plane;

  void beginFrame() { m_drawn = false; }
  // The first use in a frame clears the picture. False without the memory for
  // it: no reflection then, and no other try until the size changes.
  bool bindTargets(const Rc<dxvk::DxvkDevice>& device, const Rc<dxvk::DxvkContext>& ctx,
                   uint32_t width, uint32_t height);
  void resetTargets();
  const Rc<dxvk::DxvkImageView>& picture() const { return m_sampled; }

  // The game's view of the world mirrored at the plane (row vectors).
  static void mirrorView(D3DMATRIX& view, float height);
  // The state of a mirrored draw: both sides of its faces, coverage in alpha.
  static void mirrorState(dxvk::DxvkRasterizerState& raster, dxvk::DxvkBlendMode& blend);
  // The game's viewport and scissor at the picture's scale.
  static void scale(dxvk::DxvkViewport& viewport);

private:
  Rc<dxvk::DxvkImageView> m_color, m_sampled, m_depth;
  uint32_t m_width = 0, m_height = 0;
  bool m_drawn = false;
};

}
