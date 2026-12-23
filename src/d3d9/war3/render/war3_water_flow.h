#pragma once
#include <cmath>

namespace dxvk::war3::render {

// What a water shader needs to run its waves in another direction: the frame
// they are evaluated in, turned by this angle, and moved by (x, y).
struct WaterFlowTurn {
  float cosine = 1.0f, sine = 0.0f, x = 0.0f, y = 0.0f;
};

// The direction the player's water flows, in degrees on the ground: +X (east)
// is 0 and +Y (north) is 90, as the weather's wind. The waves of a shader run
// one way (`base`) as written; every other direction turns them as a whole,
// so the look and the seamless time wrap stay as they are. At `base` the turn
// is exactly the identity.
class WaterFlow {
public:
  explicit constexpr WaterFlow(float base) : m_base(base), m_degrees(base) { }

  // (x, y): the ground in the middle of the view. A change turns the water
  // about that point. About the map's origin the pattern would sweep past by
  // many cells for every degree while the dial is dragged.
  WaterFlowTurn turn(float degrees, float x, float y) {
    if (!std::isfinite(degrees))
      degrees = m_base;
    if (degrees != m_degrees) {
      const WaterFlowTurn from = m_turn;
      const float angle = (degrees - m_base) * (3.14159265358979f / 180.0f);
      m_turn.cosine = degrees == m_base ? 1.0f : std::cos(angle);
      m_turn.sine = degrees == m_base ? 0.0f : std::sin(angle);
      if (m_started && std::isfinite(x) && std::isfinite(y)) {
        m_turn.x += x * (from.cosine - m_turn.cosine) + y * (from.sine - m_turn.sine);
        m_turn.y += y * (from.cosine - m_turn.cosine) - x * (from.sine - m_turn.sine);
      }
      m_degrees = degrees;
    }
    m_started = true;
    return m_turn;
  }

private:
  float m_base, m_degrees;
  WaterFlowTurn m_turn = {};
  bool m_started = false;
};

} // namespace dxvk::war3::render
