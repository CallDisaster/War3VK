#include "../war3_bone_pool.cpp"
#include <cstdio>

namespace dxvk {
void Logger::info(const std::string&) {}
void Logger::warn(const std::string&) {}
}
namespace {
using namespace dxvk::war3::game;

constexpr size_t imageBytes = 0xcd8000;
alignas(16) uint8_t nativeRing[48], largeRing[48];
int resizes;
bool growthFails;

void __thiscall fakeResize(Pool* pool, uint32_t count) {
  ++resizes;
  if (growthFails) return;
  pool->capacity = count + 16;
  pool->size = count;
  pool->matrices = largeRing;
}

void put(uint8_t* at, uint32_t value) { std::memcpy(at, &value, 4); }

// The game's bytes at the three places, as in the file, relocated to `image`.
void fill(uint8_t* image, bool made) {
  const auto base = uint32_t(reinterpret_cast<uintptr_t>(image));
  static constexpr uint8_t limit[]{0x8b, 0x0d, 0, 0, 0, 0, 0x33, 0xd2, 0x8d, 0x04, 0x31, 0x3d,
                                   0x30, 0x75, 0x00, 0x00, 0x0f, 0x47, 0xca};
  static constexpr uint8_t init[]{0x68, 0x30, 0x75, 0x00, 0x00, 0xb9, 0, 0, 0, 0, 0xe8, 0x41, 0x66, 0xff, 0xff};
  std::memcpy(image + 0x139039, limit, sizeof(limit));
  put(image + 0x13903b, base + 0xbc6be4);
  std::memcpy(image + 0x1397c0, init, sizeof(init));
  put(image + 0x1397c6, base + 0xbc6bc8);
  std::memcpy(image + 0x12fe10, resizeCode.data(), resizeCode.size());
  *reinterpret_cast<Pool*>(image + 0xbc6bc8) =
      made ? Pool{30000, 30000, nativeRing, 0} : Pool{0, 0, nullptr, 0};
  resizes = 0;
  growthFails = false;
}

bool unchanged(const uint8_t* image) {
  return word(image + 0x139045) == 30000 && word(image + 0x1397c1) == 30000;
}

#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); return false; } } while (0)

bool cases(uint8_t* image) {
  auto* pool = reinterpret_cast<Pool*>(image + 0xbc6bc8);
  fill(image, true); // the ring exists: grown by the game, then the limit
  CHECK(!enlarge(image, &fakeResize));
  CHECK(resizes == 1 && pool->size == 60000 && word(image + 0x139045) == 60000);
  CHECK(word(image + 0x1397c1) == 30000);
  CHECK(enlarge(image, &fakeResize) && resizes == 1); // a second time is refused
  fill(image, false); // before the game made it: the start-up size and the limit
  CHECK(!enlarge(image, &fakeResize));
  CHECK(resizes == 0 && word(image + 0x139045) == 60000 && word(image + 0x1397c1) == 60000);
  fill(image, true); // no memory: the native limit stays
  growthFails = true;
  CHECK(enlarge(image, &fakeResize) && unchanged(image));
  fill(image, true); // another plug-in already grew the ring
  pool->size = 300000;
  CHECK(enlarge(image, &fakeResize) && resizes == 0 && unchanged(image));
  for (uint32_t at : {0x139039u, 0x13903bu, 0x139044u, 0x139045u, 0x139049u, 0x1397c0u, 0x1397c1u, 0x1397c6u,
                      0x1397cbu, 0x12fe10u, 0x12fe2fu}) { // any other edit of the code
    fill(image, true);
    image[at] ^= 1;
    CHECK(enlarge(image, &fakeResize) && resizes == 0);
    image[at] ^= 1;
    CHECK(unchanged(image));
  }
  return true;
}

bool genuine(const wchar_t* path) {
  HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  CHECK(f != INVALID_HANDLE_VALUE);
  HANDLE map = CreateFileMappingW(f, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, nullptr);
  auto* image = map ? static_cast<const uint8_t*>(MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0)) : nullptr;
  CHECK(image);
  // A mapped file is not relocated; its addresses are for the base in its header.
  const auto base = uint32_t(reinterpret_cast<const IMAGE_NT_HEADERS32*>(
      image + reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew)->OptionalHeader.ImageBase);
  CHECK(limitCode(image + limitRva, base, 30000));
  CHECK(initCode(image + initRva, base, 30000));
  CHECK(!std::memcmp(image + resizeRva, resizeCode.data(), resizeCode.size()));
  UnmapViewOfFile(image);
  CloseHandle(map);
  CloseHandle(f);
  return true;
}
} // namespace

namespace dxvk::war3::game {
bool IsGenuineRenderGameImage() { return false; }
}

int main(int argc, char** argv) {
  wchar_t path[MAX_PATH]{};
  if (argc > 2 || (argc == 2 && !MultiByteToWideChar(CP_ACP, 0, argv[1], -1, path, MAX_PATH))) return 2;
  auto* image = static_cast<uint8_t*>(VirtualAlloc(nullptr, imageBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  if (!image) return 1;
  const bool ok = cases(image) && (argc == 1 || genuine(path));
  VirtualFree(image, 0, MEM_RELEASE);
  std::printf("bone pool: %s, genuine image %s\n", ok ? "PASS" : "FAIL", argc == 2 ? "requested" : "not requested");
  return ok ? 0 : 1;
}
