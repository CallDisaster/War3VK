#pragma once

#include <cstdint>

namespace dxvk::war3::game {

// Leaves doodads and ground sectors out of the game's visible lists while the
// last picture hides them behind something (platform/war3_occlusion_view.h).
// For the game they are then in the state it already knows for everything out
// of the camera's view: alive, not drawn. Only the lists of this computer's
// picture change, nothing a map script or another player can see.
//
// Environment WARVK_OCCLUSION_CULL: 0 off, 1 on; n > 1 switches every n frames
// (comparisons).

struct OcclusionLight {
  float at[3];
  float range;
};

struct OcclusionStatus {
  bool installed = false;
  uint64_t frames = 0;        // frames with an answer
  uint64_t framesMoved = 0;   // of them with a reprojected picture
  uint64_t framesStale = 0;   // the picture was too old
  uint64_t framesRested = 0;  // there was too little to leave out
  uint64_t sectors = 0, sectorsHidden = 0;
  uint64_t doodads = 0, doodadsHidden = 0;
  uint64_t prepareMicros = 0;
  // Why the others stayed: the box shows, its shadow, its reflection, a light
  // reaches it, it has parts beyond its box (lights, attached effects).
  uint64_t stayed[2][5] = {}; // sectors, doodads
};

// Once per process, on the game's thread. Refuses any other Game.dll.
void InstallOcclusionCull();
// The frame `frame` begins. Lights that throw shadows of what they reach.
void OcclusionBeginFrame(uint32_t frame, bool allowed, const OcclusionLight* lights, uint32_t count);
// The world is another one: no picture of the old one counts.
void OcclusionWorldChanged();
// The host may make a picture of this frame.
bool OcclusionLooks();
const OcclusionStatus& QueryOcclusionStatus();

} // namespace dxvk::war3::game
