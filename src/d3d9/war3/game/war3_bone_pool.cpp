#include "war3_bone_pool.h"
#include <windows.h>
#ifndef _WIN64
#include <array>
#include <atomic>
#include <cstring>
#include "war3_geoset_rings.h"
#include "../../../util/log/log.h"

namespace dxvk::war3::game {
namespace {
constexpr uint32_t nativeCount = 30000;
// Twice the native ring: +1.4 MiB. Slots must stay below 65,536, the number of
// slots the shadow producer keeps (kSlotBlendedPaletteCacheSize in
// war3_model_hook.cpp).
constexpr uint32_t largeCount = 60000;
static_assert(largeCount > nativeCount && largeCount <= 65536);

constexpr uint32_t resizeRva = 0x12fe10;   // __thiscall(pool, count): grows, keeps the old entries
constexpr uint32_t limitRva = 0x139039;    // allocator: wrap to 0 past the native count
constexpr uint32_t limitImmediate = 12;
constexpr uint32_t initRva = 0x1397c0;     // start-up: size the ring
constexpr uint32_t initImmediate = 1;
constexpr uint32_t poolRva = 0xbc6bc8;     // capacity, size, matrices, growth step

// Absolute addresses inside the code are relocated with the module; they are
// checked as "module base + RVA" below.
constexpr std::array<uint8_t, 32> resizeCode{
  0x55, 0x8b, 0xec, 0x56, 0x8b, 0xf1, 0x57, 0x8b, 0x7d, 0x08, 0x3b, 0x7e, 0x04, 0x0f, 0x86, 0xa0,
  0x00, 0x00, 0x00, 0x3b, 0x3e, 0x76, 0x2b, 0x53, 0x8b, 0x5e, 0x0c, 0x85, 0xdb, 0x75, 0x08, 0x57};

struct Pool {
  uint32_t capacity;
  uint32_t size;
  uint8_t* matrices;
  uint32_t step;
};

uint32_t word(const uint8_t* p) {
  uint32_t value;
  std::memcpy(&value, p, sizeof(value));
  return value;
}

// mov ecx,[cursor]; xor edx,edx; lea eax,[ecx+esi]; cmp eax,count; cmova ecx,edx
bool limitCode(const uint8_t* p, uint32_t base, uint32_t count) {
  static constexpr uint8_t middle[]{0x33, 0xd2, 0x8d, 0x04, 0x31, 0x3d};
  static constexpr uint8_t tail[]{0x0f, 0x47, 0xca};
  return p[0] == 0x8b && p[1] == 0x0d && word(p + 2) == base + 0xbc6be4 &&
         !std::memcmp(p + 6, middle, sizeof(middle)) && word(p + limitImmediate) == count &&
         !std::memcmp(p + 16, tail, sizeof(tail));
}

// push count; mov ecx,pool; call resize
bool initCode(const uint8_t* p, uint32_t base, uint32_t count) {
  return p[0] == 0x68 && word(p + initImmediate) == count && p[5] == 0xb9 && word(p + 6) == base + poolRva &&
         p[10] == 0xe8 && word(p + 11) == resizeRva - (initRva + 15);
}

bool writeWord(uint8_t* at, uint32_t value) {
  DWORD previous, ignored;
  if (!VirtualProtect(at, sizeof(value), PAGE_EXECUTE_READWRITE, &previous)) return false;
  std::memcpy(at, &value, sizeof(value));
  FlushInstructionCache(GetCurrentProcess(), at, sizeof(value));
  VirtualProtect(at, sizeof(value), previous, &ignored);
  return true;
}

using Resize = void (__thiscall*)(Pool*, uint32_t);

// The allocator's limit is raised last: until then it hands out only entries
// that exist. Nothing here points into WarVK, so it is never undone.
const char* enlarge(uint8_t* image, Resize resize) {
  const auto base = uint32_t(reinterpret_cast<uintptr_t>(image));
  auto* limit = image + limitRva;
  auto* init = image + initRva;
  auto* pool = reinterpret_cast<Pool*>(image + poolRva);
  if (!limitCode(limit, base, nativeCount) || !initCode(init, base, nativeCount) ||
      std::memcmp(image + resizeRva, resizeCode.data(), resizeCode.size()))
    return "the game's code differs";
  if (pool->size == 0 && pool->matrices == nullptr) {
    // Not made yet: the game itself makes the large ring.
    if (!writeWord(init + initImmediate, largeCount)) return "write failed";
  } else {
    if (pool->size != nativeCount || pool->matrices == nullptr) return "the ring differs";
    resize(pool, largeCount);
    if (pool->size != largeCount || pool->capacity < largeCount || pool->matrices == nullptr)
      return "the game could not grow the ring";
  }
  return writeWord(limit + limitImmediate, largeCount) ? nullptr : "write failed";
}

bool requested() {
  wchar_t value[2]{};
  return !(GetEnvironmentVariableW(L"WARVK_LARGE_BONE_POOL", value, 2) == 1 && value[0] == L'0');
}
} // namespace

void EnlargeBonePool() {
  static std::atomic<bool> done{false};
  if (done.exchange(true) || !requested()) return;
  auto* image = reinterpret_cast<uint8_t*>(GetModuleHandleW(L"Game.dll"));
  const char* refused = image && IsGenuineRenderGameImage()
      ? enlarge(image, reinterpret_cast<Resize>(image + resizeRva))
      : "not the verified 1.27a Game.dll";
  if (refused)
    Logger::warn(std::string("WarVK bone pool: kept the game's size, ") + refused);
  else
    Logger::info("WarVK bone pool: 60000 matrices per frame (game: 30000)");
}
} // namespace dxvk::war3::game
#else
namespace dxvk::war3::game {
void EnlargeBonePool() {}
}
#endif
