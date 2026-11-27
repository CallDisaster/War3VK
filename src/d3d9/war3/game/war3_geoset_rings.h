#pragma once
#include <cstdint>

namespace dxvk::war3::game {
// Called on the native creation/release thread, outside any game draw.
bool IsGenuineRenderGameImage();
void AcquireGeosetRings();
void ReleaseGeosetRings();
}
