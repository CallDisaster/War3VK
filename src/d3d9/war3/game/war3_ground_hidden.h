#pragma once
// The map hides the game's own ground (`warvk:v1;terrain.setHidden;b:1`).
//
// A map whose ground is its own meshes (a real-terrain set with more relief
// than the game's terrain holds) keeps the terrain for pathing and the
// camera's height only. Its ground draws are tagged for the host, which skips
// them; they send no shadow-caster record. Reset with every map.
#include <atomic>

namespace dxvk::war3::game {
inline std::atomic<bool> g_groundHidden{false};
inline void SetGroundHidden(bool hidden) { g_groundHidden.store(hidden, std::memory_order_relaxed); }
inline bool GroundHidden() { return g_groundHidden.load(std::memory_order_relaxed); }
inline void ResetGroundHidden() { SetGroundHidden(false); }
}
