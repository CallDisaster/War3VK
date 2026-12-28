#pragma once
#include <atomic>
#include <cstdint>

namespace dxvk::war3::game {
// All models drawn in a frame share one ring of bone matrices in Game.dll. The
// ring is filled before anything is drawn, so a frame that needs more than it
// holds overwrites the bones of the first models: they are drawn with other
// models' bones and look torn. The game makes it 30,000 long; WarVK makes it
// `scale` times that (Performance.BonePool), once per process, on the thread
// that creates the game's device.
constexpr uint32_t BonePoolNative = 30000;
constexpr uint32_t BonePoolMostScale = 16;
constexpr uint32_t BonePoolMatrixBytes = 48;
void EnlargeBonePool(uint32_t scale);

// How many matrices the ring holds in this run; 0 when it could not be read
// (another Game.dll, or before the first device).
inline std::atomic<uint32_t> bonePoolSize{0};

// The readers in process take a part's place in the ring only below this. The
// ring's size once it is known, until then half of the game's own.
inline uint32_t BonePoolReadable() {
  const uint32_t size = bonePoolSize.load(std::memory_order_relaxed);
  return size ? size : 0x3a98u;
}
}
