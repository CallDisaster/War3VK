#pragma once
#include <filesystem>
#include <vector>
#include <cstdint>
namespace warvk::cinema {
struct Pixels { uint32_t width=0,height=0; std::vector<uint8_t> bgra; };
Pixels decodeImage(const std::vector<uint8_t>& encoded);
struct PngTiming { double totalMs = 0, streamMs = 0; };
void writePng(const std::filesystem::path& path,uint32_t width,uint32_t height,const uint8_t* bgra,
              PngTiming* timing = nullptr);
}
