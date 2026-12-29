#pragma once

#include <cstdint>

namespace dxvk::war3 {

// What a loaded Game.dll says about itself.
struct GameIdentity {
  uint32_t timestamp = 0u; // PE header
  uint32_t imageSize = 0u;
  uint16_t version[4] = {}; // file version, all zero when there is none
};

// Every address WarVK uses belongs to 1.27a (1.27.0.52240). 1.27b calls itself
// 1.27 too (1.27.1.7085), but its code stands elsewhere, so the first two
// numbers prove nothing. The version alone is enough for a 1.27a that some
// tool added a section to; the header alone for one without a version.
constexpr bool IsGame127a(const GameIdentity& game) {
  return (game.timestamp == 0x56bd0e1cu && game.imageSize == 0x00cd8000u) ||
         (game.version[0] == 1u && game.version[1] == 27u && game.version[2] == 0u && game.version[3] == 52240u);
}

} // namespace dxvk::war3
