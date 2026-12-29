#pragma once

#include <cstdint>

namespace dxvk::war3::game {

// Our shadows are drawn from what the game draws, and the game draws only what
// stands inside the camera's view. So the shadow of a unit vanished the moment
// the unit itself left the picture. Here units, buildings, items and effects
// just outside stay in the game's drawing list for as long as their shadow
// falls into the view (war3_shadow_sweep.h). So do decorations, which the game
// keeps apart.
//
// For the rest of the game they are still out of view: the answer that switches
// health bars, highlights and "seen" marks does not change. Only the list of
// this computer's picture does, nothing a map script or another player can see.
//
// Environment WARVK_OFFSCREEN_SHADOWS: 0 off, 1 on; n > 1 switches every n
// frames (comparisons).

struct OffscreenShadowStatus {
  bool installed = false;
  uint64_t frames = 0;
  uint64_t active = 0;   // of them with a shadow to look for
  uint64_t tested = 0;   // things outside the view
  uint64_t kept = 0;     // of them drawn for their shadow
  uint64_t passed = 0;   // looked at only because of the larger rectangle, and left alone
  uint64_t micros = 0;   // in all of the game's gathering in these, the drawing not included
  uint64_t doodadsTested = 0; // decorations that are not in the game's list
  uint64_t doodadsKept = 0;   // of them drawn for their shadow
  uint64_t doodadMicros = 0;
};

// Once per process. Refuses any other Game.dll.
void InstallOffscreenShadows();
// The light of the frame, from the pass that resolves it (any thread). It
// counts for a second: without a shadow pass nothing is kept.
// `direction` is from the sun; `sun`, `lights`: they throw shadows.
void PublishShadowLight(bool wanted, bool sun, const float direction[3], bool lights);
OffscreenShadowStatus QueryOffscreenShadowStatus();

} // namespace dxvk::war3::game
