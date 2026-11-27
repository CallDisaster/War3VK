#pragma once

namespace dxvk::war3::game {
// Map/main-thread operations. The limit belongs to the current world camera.
bool SetCameraLimits(float farMaximum, float nearPlane) noexcept;
void RestoreCameraLimits() noexcept;
bool SetEditorCameraLimits(float maximum, float nearPlane) noexcept;
void RestoreEditorCameraLimits() noexcept;
}
