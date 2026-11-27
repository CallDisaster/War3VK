#pragma once
#include <cstdint>
namespace dxvk::war3::tools::livelink {
void start();
void stop();
void pump();       // Game message pump and simulation tick only.
void mapReset();   // Before old public JAPI IDs are retired.
bool enabled();
void publish(const float* view, const float* projection, uint32_t viewportX, uint32_t viewportY,
    uint32_t viewportWidth, uint32_t viewportHeight, uint32_t windowWidth, uint32_t windowHeight);
}
