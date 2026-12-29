#include "war3_offscreen_shadows.h"

#ifdef _WIN64
namespace dxvk::war3::game {
void InstallOffscreenShadows() { }
void PublishShadowLight(bool, bool, const float*, bool) { }
OffscreenShadowStatus QueryOffscreenShadowStatus() { return {}; }
}
#else
#include "war3_geoset_rings.h"
#include "war3_shadow_sweep.h"
#include "../../d3d9_war3_light.h"
#include "../../../util/log/log.h"
#include "../../../util/util_string.h"

#include <MinHook.h>
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

namespace dxvk::war3::game {
namespace {
using Byte = uint8_t;
namespace sweep = warvk::sweep;
template<typename T> T field(const Byte* p, unsigned offset) {
  T value;
  std::memcpy(&value, p + offset, sizeof(value));
  return value;
}

// 368E90 fills the world's three drawing lists: it asks for all units, items
// and effects on a rectangle of the ground and walks the sprites of each
// (1854A0) with 0CB4A0, which updates a sprite (184F00: animation, colour) and
// lists it if that says its sphere is in the view (0D2060).
// 368E90 takes the world in ECX and nothing else: it saves EDI late (368F3F),
// but never reads the caller's.
constexpr unsigned gatherWorld = 0x368e90;
constexpr unsigned visitSprite = 0x0cb4a0;
constexpr unsigned testSphere = 0x0d2060;
constexpr unsigned updateSprite = 0x184f00;
constexpr unsigned listAdd = 0x0cb110;
constexpr unsigned modelSphere = 0x137ef0;
constexpr unsigned viewPlanes = 0xbda468;
constexpr unsigned terrainObject = 0xbee158;
// CSpriteUber_ and CSpriteMini_, each also as the class that is allocated.
constexpr unsigned uberTables[] = {0x96485c, 0x9647bc};
constexpr unsigned miniTables[] = {0x9648d4, 0x9646f4};

constexpr Byte gatherCode[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x70, 0xa1};
constexpr Byte visitCode[] = {0x56, 0x57, 0x8b, 0xf2, 0x8b, 0xf9, 0x6a, 0x00, 0x51, 0xf3, 0x0f, 0x10, 0x46, 0x04};
constexpr Byte sphereCode[] = {0x55, 0x8b, 0xec, 0xf3, 0x0f, 0x10, 0x11, 0x0f, 0x57, 0xf6, 0xf3, 0x0f, 0x10, 0x59, 0x04};
constexpr Byte updateCode[] = {0x55, 0x8b, 0xec, 0x8b, 0x01, 0xf3, 0x0f, 0x10, 0x45, 0x08, 0x6a, 0x00};
constexpr Byte addCode[] = {0x55, 0x8b, 0xec, 0x56, 0x8b, 0xf1, 0x8b, 0x46, 0x14, 0x3b, 0x46, 0x08};
constexpr Byte modelCode[] = {0x55, 0x8b, 0xec, 0x51, 0x56, 0x8b, 0xf2, 0x57, 0x8b, 0xf9, 0x83, 0x7e, 0x34, 0x00};

constexpr float Tall = 600.0f;       // higher casters are not looked for further out
constexpr float MostGrown = 2560.0f; // the rectangle toward the sun
constexpr float RingMargin = 256.0f;

// What 0CB4A0 is given.
struct Query {
  Byte* root;
  float seconds;
  uint32_t second;
  uint32_t owner;
  uint32_t visible; // the answer to the caller: the root was listed
  Byte* list;
};
static_assert(sizeof(Query) == 24u);

struct LightAt {
  float at[3];
  float range;
};

using Gather = int(__thiscall*)(Byte*);
using Visit = int(__fastcall*)(Byte*, Query*);
using TestSphere = int(__fastcall*)(const float*, const float*, float);
using UpdateSprite = int(__fastcall*)(Byte*, uint32_t, float, uint32_t);
using ListAdd = int(__thiscall*)(Byte*, Byte*, uint32_t);
using ModelSphere = void(__fastcall*)(Byte*, Byte*, float*);

Byte* base = nullptr;
Gather gatherNext = nullptr;
Visit visitNext = nullptr;
TestSphere sphereNext = nullptr;
OffscreenShadowStatus status;
uint32_t alternate = 0;

struct Published {
  std::mutex mutex;
  bool wanted = false, sun = false, lights = false;
  float direction[3] = {};
  ULONGLONG at = 0;
} published;

// The gathering that runs now, on the game's thread.
struct Scope {
  Byte* lists[3] = {};
  float rect[4] = {}; // the game's own
  sweep::Ground ground;
  sweep::Sun sun;
  std::vector<LightAt> lights;
  bool active = false;
  bool armed = false; // the next sphere is that of a thing to keep
  bool kept = false;  // it was out of the view
  const Byte* passed = nullptr; // the last root that was passed over
} scope;

// The ground the last view listed; without one, the lowest of the map.
void readGround(const Byte* world) {
  sweep::Ground& ground = scope.ground;
  ground.everywhere(field<float>(world, 0x394), INFINITY);
  const Byte* terrain = field<const Byte*>(base, terrainObject);
  if (!terrain)
    return;
  const uint32_t all = field<uint32_t>(terrain, 0x100), count = field<uint32_t>(terrain, 0x110);
  const Byte* sectors = field<const Byte*>(terrain, 0x104);
  const Byte* const* list = field<const Byte* const*>(terrain, 0x114);
  if (!sectors || !list || !count || count > field<uint32_t>(terrain, 0x10c) || all > 65536u || count > all)
    return;
  // The list may be of a map that is gone.
  for (uint32_t i = 0; i < count; ++i) {
    const uintptr_t offset = uintptr_t(list[i]) - uintptr_t(sectors);
    if (offset >= uintptr_t(all) * 0x94u || offset % 0x94u)
      return;
  }
  const bool known = ground.set([&](uint32_t i, float& x, float& y, float& low, float& high) {
    if (i >= count)
      return false;
    x = field<float>(list[i], 0x38);
    y = field<float>(list[i], 0x3c);
    low = field<float>(list[i], 0x40);
    high = field<float>(list[i], 0x44);
    return true;
  });
  if (!known)
    ground.everywhere(std::isfinite(ground.lowest) ? ground.lowest : field<float>(world, 0x394), INFINITY);
}

bool begin(Byte* world) {
  scope.active = scope.armed = false;
  scope.passed = nullptr;
  scope.sun = {};
  scope.lights.clear();
  bool lights = false;
  {
    std::lock_guard<std::mutex> lock(published.mutex);
    if (!published.wanted || GetTickCount64() - published.at > 1000u)
      return false;
    if (published.sun)
      scope.sun.set(published.direction[0], published.direction[1], published.direction[2]);
    lights = published.lights;
  }
  const sweep::Volume view{reinterpret_cast<const float*>(base + viewPlanes)};
  if (lights && War3LightManager::Instance().HasActiveLights()) {
    for (const War3PointLight& light : War3LightManager::Instance().GetActiveLights()) {
      const LightAt one = {{light.position.x, light.position.y, light.position.z}, std::max(1.0f, light.position.w)};
      if (light.active && light.params.x > 0.0f && view.touches(one.at, one.range))
        scope.lights.push_back(one);
    }
  }
  if (!scope.sun.shines() && scope.lights.empty())
    return false;
  std::memcpy(scope.rect, world + 0x1d4, sizeof(scope.rect));
  for (float edge : scope.rect)
    if (!std::isfinite(edge))
      return false;
  readGround(world);
  if (!std::isfinite(scope.ground.lowest))
    return false;
  for (unsigned i = 0; i < 3; ++i)
    scope.lists[i] = field<Byte*>(world, 0x16cu + 4u * i);
  scope.active = true;
  return true;
}

// The sphere of a sprite as the game places it: `radius` is the model's own,
// the game leaves out the scale. A shadow must not (`scaled`).
bool sphereOf(Byte* sprite, float at[3], float& radius, float& scaled) {
  const unsigned table = unsigned(uintptr_t(field<Byte*>(sprite, 0)) - uintptr_t(base));
  unsigned turn, place;
  if (table == uberTables[0] || table == uberTables[1]) {
    turn = 0x108u;
    place = 0xc0u;
  } else if (table == miniTables[0] || table == miniTables[1]) {
    turn = 0x64u;
    place = 0x88u;
  } else {
    return false;
  }
  Byte* model = field<Byte*>(sprite, 0x20);
  Byte* data = model ? field<Byte*>(model, 0x9c) : nullptr;
  if (!data)
    return false;
  float own[4];
  reinterpret_cast<ModelSphere>(base + modelSphere)(model, data, own);
  float m[9], p[3];
  std::memcpy(m, sprite + turn, sizeof(m));
  std::memcpy(p, sprite + place, sizeof(p));
  float scale = 0.0f;
  for (int r = 0; r < 3; ++r)
    scale = std::max(scale, m[3 * r] * m[3 * r] + m[3 * r + 1] * m[3 * r + 1] + m[3 * r + 2] * m[3 * r + 2]);
  scale = std::sqrt(scale);
  for (int a = 0; a < 3; ++a)
    at[a] = p[a] + own[0] * m[a] + own[1] * m[3 + a] + own[2] * m[6 + a];
  radius = own[3];
  scaled = own[3] * std::max(scale, 1.0f);
  return std::isfinite(at[0]) && std::isfinite(at[1]) && std::isfinite(at[2]) && std::isfinite(scaled) &&
      radius > 0.0f && scaled < 1.0e5f;
}

bool shades(const sweep::Volume& view, const float at[3], float radius) {
  if (sweep::ShadowReaches(view, scope.sun, at, radius, scope.ground))
    return true;
  for (const LightAt& light : scope.lights) {
    float square = 0.0f;
    for (int a = 0; a < 3; ++a)
      square += (at[a] - light.at[a]) * (at[a] - light.at[a]);
    if (square < (light.range + radius) * (light.range + radius))
      return true;
  }
  return false;
}

__attribute__((force_align_arg_pointer)) int __fastcall visit(Byte* sprite, Query* query) {
  if (!scope.active || !sprite ||
      (query->list != scope.lists[0] && query->list != scope.lists[1] && query->list != scope.lists[2]))
    return visitNext(sprite, query);
  sweep::Visited what;
  what.root = sprite == query->root;
  if (what.root) {
    float at[3], radius, scaled;
    if (!sphereOf(sprite, at, radius, scaled))
      return visitNext(sprite, query);
    const sweep::Volume view{reinterpret_cast<const float*>(base + viewPlanes)};
    what.inView = view.touches(at, radius);
    if (!what.inView) {
      ++status.tested;
      what.shades = shades(view, at, scaled);
      what.inGameRect = sweep::InRect(scope.rect, at[0], at[1], RingMargin);
      what.moves = field<int32_t>(sprite, 0x1c) > 0; // 18F030 runs the list there
    }
  } else {
    what.rootPassed = scope.passed == query->root;
  }
  switch (sweep::WayOf(what)) {
    case sweep::Visit::PassOver:
      if (what.root) {
        scope.passed = sprite;
        ++status.passed;
      }
      return 1;
    case sweep::Visit::AsGame:
      return visitNext(sprite, query);
    case sweep::Visit::Keep:
      break;
  }
  // 0CB4A0 itself, but what is out of the view is listed without the answer
  // that it is visible. The update may move the sphere: its own test decides.
  scope.armed = true;
  scope.kept = false;
  const int listed = reinterpret_cast<UpdateSprite>(base + updateSprite)(sprite, query->second, query->seconds, 0u);
  scope.armed = false;
  if (listed) {
    if (!scope.kept)
      query->visible = 1u;
    status.kept += scope.kept ? 1u : 0u;
    reinterpret_cast<ListAdd>(base + listAdd)(query->list, sprite, query->owner);
  }
  return 1;
}

__attribute__((force_align_arg_pointer)) int __fastcall sphere(const float* at, const float* planes, float radius) {
  const int inside = sphereNext(at, planes, radius);
  if (!scope.armed)
    return inside;
  scope.armed = false; // what follows in the same update is not the thing itself
  if (inside)
    return inside;
  scope.kept = true;
  return 1;
}

double milliseconds() {
  LARGE_INTEGER now, frequency;
  QueryPerformanceCounter(&now);
  QueryPerformanceFrequency(&frequency);
  return double(now.QuadPart) * 1000.0 / double(frequency.QuadPart);
}

// Comparisons: the mean time between two frames and that of the gathering, off
// and on. `from`: when this frame's gathering began.
void compare(uint64_t frame, bool on, double from) {
  static double last = 0.0, sum[2] = {}, own[2] = {};
  static uint64_t count[2] = {};
  const double ms = from - last;
  last = from;
  // The first frames after a switch still show the other way.
  if (frame % alternate >= 8u && ms < 100.0) {
    sum[on] += ms;
    own[on] += milliseconds() - from;
    ++count[on];
  }
  if ((frame % (alternate * 10u)) == 0u) {
    const double n[2] = {double(std::max<uint64_t>(count[0], 1u)), double(std::max<uint64_t>(count[1], 1u))};
    Logger::info(str::format("WarVK shadows from outside the view: ms per frame off=", sum[0] / n[0], " on=", sum[1] / n[1],
        " gathering off=", own[0] / n[0], " on=", own[1] / n[1], " frames=", count[0], "/", count[1]));
    for (int i = 0; i < 2; ++i) {
      sum[i] = own[i] = 0.0;
      count[i] = 0;
    }
  }
}

__attribute__((force_align_arg_pointer)) int __fastcall gather(Byte* world, void*) {
  const uint64_t frame = ++status.frames;
  const bool off = alternate && !((frame / alternate) & 1u);
  const double from = milliseconds();
  if (scope.active || off || !begin(world)) {
    const int result = gatherNext(world);
    if (off)
      compare(frame, false, from);
    return result;
  }
  // The cells behind the rectangle keep the game's: it goes on updating what is
  // outside of them once in eight frames (370D50).
  float rect[4];
  std::memcpy(rect, scope.rect, sizeof(rect));
  sweep::GrowTowardSun(rect, scope.sun, Tall, MostGrown);
  for (const LightAt& light : scope.lights)
    sweep::GrowToCircle(rect, light.at, light.range);
  std::memcpy(world + 0x1d4, rect, sizeof(rect));
  const int result = gatherNext(world);
  std::memcpy(world + 0x1d4, scope.rect, sizeof(scope.rect));
  scope.active = false;
  ++status.active;
  status.micros += uint64_t((milliseconds() - from) * 1000.0);
  if (alternate)
    compare(frame, true, from);
  if ((status.active % 7200u) == 1u)
    Logger::info(str::format("WarVK shadows from outside the view: frames=", status.active, " outside=", status.tested,
        " kept=", status.kept, " passed=", status.passed, " gather=", status.micros / status.active, "us"));
  return result;
}

const char* install() {
  base = reinterpret_cast<Byte*>(GetModuleHandleW(L"Game.dll"));
  if (!base || !IsGenuineRenderGameImage())
    return "not the verified 1.27a Game.dll";
  const auto same = [](unsigned at, const Byte* code, size_t bytes) { return !std::memcmp(base + at, code, bytes); };
  if (!same(gatherWorld, gatherCode, sizeof(gatherCode)) || !same(testSphere, sphereCode, sizeof(sphereCode)) ||
      !same(visitSprite, visitCode, sizeof(visitCode)) || !same(modelSphere, modelCode, sizeof(modelCode)))
    return "the game's code differs";
  // These two are only called. In a single process WarVK's own hooks stand at
  // their start (a jump) and pass the call on.
  if ((!same(updateSprite, updateCode, sizeof(updateCode)) && base[updateSprite] != 0xe9) ||
      (!same(listAdd, addCode, sizeof(addCode)) && base[listAdd] != 0xe9))
    return "the game's list code differs";
  const auto initialized = MH_Initialize();
  if (initialized != MH_OK && initialized != MH_ERROR_ALREADY_INITIALIZED)
    return "hooks";
  struct One {
    unsigned at;
    void* to;
    void** next;
  };
  const One hooks[] = {
      {testSphere, reinterpret_cast<void*>(sphere), reinterpret_cast<void**>(&sphereNext)},
      {visitSprite, reinterpret_cast<void*>(visit), reinterpret_cast<void**>(&visitNext)},
      {gatherWorld, reinterpret_cast<void*>(gather), reinterpret_cast<void**>(&gatherNext)},
  };
  bool good = true;
  for (const One& hook : hooks)
    good = good && MH_CreateHook(base + hook.at, hook.to, hook.next) == MH_OK;
  for (const One& hook : hooks)
    good = good && MH_EnableHook(base + hook.at) == MH_OK;
  if (good)
    return nullptr;
  for (const One& hook : hooks)
    if (*hook.next)
      MH_RemoveHook(base + hook.at);
  return "hooks not installed";
}
} // namespace

void InstallOffscreenShadows() {
  static std::once_flag once;
  std::call_once(once, [] {
    const char* value = std::getenv("WARVK_OFFSCREEN_SHADOWS");
    const int mode = value ? std::atoi(value) : 1;
    if (mode <= 0) {
      Logger::info("WarVK shadows from outside the view: off (WARVK_OFFSCREEN_SHADOWS)");
      return;
    }
    if (const char* refused = install()) {
      Logger::warn(std::string("WarVK shadows from outside the view: off, ") + refused);
      return;
    }
    alternate = mode > 1 ? uint32_t(mode) : 0u;
    status.installed = true;
    Logger::info("WarVK shadows from outside the view: ready");
  });
}

void PublishShadowLight(bool wanted, bool sun, const float direction[3], bool lights) {
  if (!status.installed)
    return;
  std::lock_guard<std::mutex> lock(published.mutex);
  published.wanted = wanted;
  published.sun = sun;
  published.lights = lights;
  std::memcpy(published.direction, direction, sizeof(published.direction));
  published.at = GetTickCount64();
}

OffscreenShadowStatus QueryOffscreenShadowStatus() { return status; }

} // namespace dxvk::war3::game
#endif
