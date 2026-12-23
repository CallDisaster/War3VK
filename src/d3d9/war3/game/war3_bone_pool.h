#pragma once
#include <cstdint>

namespace dxvk::war3::game {
// All models drawn in a frame share one ring of bone matrices in Game.dll. The
// ring is filled before anything is drawn, so a frame that needs more than its
// 30,000 entries overwrites the bones of the first models: they are drawn with
// other models' bones and look torn. This makes the ring larger, once per
// process, on the thread that creates the game's device.
void EnlargeBonePool();
}
