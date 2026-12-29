#include "war3_offscreen_shadows.h"

#ifdef _WIN64
namespace dxvk::war3::game {
void InstallOffscreenShadows() { }
void PublishShadowLight(bool, bool, const float*, bool) { }
OffscreenShadowStatus QueryOffscreenShadowStatus() { return {}; }
}
#else
#include "war3_doodad_box.h"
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

// The naked stub jumps through this by its C name (see war3_far_doodads.cpp).
extern "C" {
void* w1OffscreenDoodadsNext = nullptr;
}

namespace dxvk::war3::game {
namespace {
using Byte = uint8_t;
namespace sweep = warvk::sweep;
using doodad::field;
template<typename T> void store(Byte* p, unsigned offset, T value) {
  std::memcpy(p + offset, &value, sizeof(value));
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

// 76EF80 walks the ground (7417C0) and the decorations (75DDF0) for a view and
// leaves the decorations to draw as a list of their numbers. The hook stands
// behind both walks: EBP-0x104 is the region of the view, its box on the map
// first and its planes from 0x58 on. A decoration is registered in every
// square of 512 its box touches; its record says where and how it stands.
constexpr unsigned viewWalked = 0x76efda;
constexpr unsigned doodadsObject = 0xbee15c;
constexpr unsigned doodadsTable = 0xa59c7c;
constexpr unsigned doodadSquare = 0x7524d0;
constexpr unsigned doodadBounds = 0x753a00;
constexpr unsigned doodadModel = 0x756e00; // creates the model of one never seen
constexpr unsigned listGrow = 0x02a6e0;
constexpr unsigned recordSize = 0x188;

constexpr Byte viewCode[] = {0x8b, 0x4d, 0xfc, 0x5f, 0x33, 0xcd, 0x5e, 0xe8};
constexpr Byte squareCode[] = {0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08, 0x56, 0x57, 0x8b, 0xf9};
constexpr Byte boundsCode[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c, 0x8d, 0x45, 0xf4, 0x56};
constexpr Byte growCode[] = {0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08, 0x53, 0x56, 0x57, 0x6a, 0x10};

constexpr Byte gatherCode[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x70, 0xa1};
constexpr Byte visitCode[] = {0x56, 0x57, 0x8b, 0xf2, 0x8b, 0xf9, 0x6a, 0x00, 0x51, 0xf3, 0x0f, 0x10, 0x46, 0x04};
constexpr Byte sphereCode[] = {0x55, 0x8b, 0xec, 0xf3, 0x0f, 0x10, 0x11, 0x0f, 0x57, 0xf6, 0xf3, 0x0f, 0x10, 0x59, 0x04};
constexpr Byte updateCode[] = {0x55, 0x8b, 0xec, 0x8b, 0x01, 0xf3, 0x0f, 0x10, 0x45, 0x08, 0x6a, 0x00};
constexpr Byte addCode[] = {0x55, 0x8b, 0xec, 0x56, 0x8b, 0xf1, 0x8b, 0x46, 0x14, 0x3b, 0x46, 0x08};
constexpr Byte modelCode[] = {0x55, 0x8b, 0xec, 0x51, 0x56, 0x8b, 0xf2, 0x57, 0x8b, 0xf9, 0x83, 0x7e, 0x34, 0x00};

constexpr float Tall = 600.0f;       // how high casters are looked for, at least
constexpr float Tallest = 4096.0f;   // a model that claims more says it to be drawn always
constexpr float MostGrown = 2560.0f; // the rectangle toward the sun
constexpr float Wide = 256.0f;       // how far from its place a body reaches, at least
constexpr float Widest = 1280.0f;
constexpr float RingMargin = 256.0f;

struct Sphere {
  float at[3];
  float radius;
};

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
  bool doodads = false; // what `begin` found is still to be used for the decorations
  const Byte* world = nullptr;
  float tall = Tall;    // the highest unit or building met in this world
  float wide = Wide;    // the one that reaches furthest from its place
} scope;

// The decorations of the map.
struct Decorations {
  const Byte* records = nullptr;
  const Byte* cells = nullptr;
  uint32_t count = 0;
  uint32_t turn = 0;            // the number of the walk
  std::vector<uint32_t> looked; // by record: the last walk that came to it
  doodad::GeometryBoxes geometry;
  float tall = Tall;
} decorations;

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
  scope.active = scope.armed = scope.doodads = false;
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
  if (scope.world != world) {
    scope.world = world;
    scope.tall = Tall;
    scope.wide = Wide;
  }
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

// The sphere of a sprite as the game asks for it (`game`), and that of what is
// drawn (`drawn`), which is what throws the shadow.
//
// SetUnitScale and the size the object data gives a unit are kept apart from the
// matrix (read by 183510 and 183520) and only enter it when the model is posed (182270,
// 182502), after that test: the game asks for a unit of its plain size, and one
// drawn three times as large is dropped while most of it is still in the picture.
bool sphereOf(Byte* sprite, Sphere& game, Sphere& drawn) {
  const unsigned table = unsigned(uintptr_t(field<Byte*>(sprite, 0)) - uintptr_t(base));
  unsigned turn, place, size;
  if (table == uberTables[0] || table == uberTables[1]) {
    turn = 0x108u;
    place = 0xc0u;
    size = 0xe8u;
  } else if (table == miniTables[0] || table == miniTables[1]) {
    turn = 0x64u;
    place = 0x88u;
    size = 0x94u;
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
  float apart = field<float>(sprite, size);
  if (!(apart > 0.0f) || !std::isfinite(apart))
    apart = 1.0f;
  bool good = true;
  for (int a = 0; a < 3; ++a) {
    const float off = own[0] * m[a] + own[1] * m[3 + a] + own[2] * m[6 + a];
    game.at[a] = p[a] + off;
    drawn.at[a] = p[a] + off * apart;
    good = good && std::isfinite(game.at[a]) && std::isfinite(drawn.at[a]);
  }
  game.radius = own[3];
  drawn.radius = own[3] * std::max(scale, 1.0f) * apart;
  if (!good || !(game.radius > 0.0f) || !(drawn.radius < 1.0e5f))
    return false;
  const float height = drawn.at[2] + drawn.radius - p[2];
  if (height > scope.tall && height <= Tallest)
    scope.tall = height;
  const float reach = std::max(std::fabs(drawn.at[0] - p[0]), std::fabs(drawn.at[1] - p[1])) + drawn.radius;
  if (reach > scope.wide && drawn.radius <= Tallest)
    scope.wide = std::min(reach, Widest);
  return true;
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

using Bounds = void(__thiscall*)(Byte*, const Byte*, float*, float*);

bool shades(const sweep::Volume& view, const doodad::occlusion::Box& box) {
  if (sweep::ShadowReaches(view, scope.sun, box.low, box.high, scope.ground))
    return true;
  for (const LightAt& light : scope.lights) {
    float square = 0.0f;
    for (int a = 0; a < 3; ++a) {
      const float d = std::max({box.low[a] - light.at[a], light.at[a] - box.high[a], 0.0f});
      square += d * d;
    }
    if (square < light.range * light.range)
      return true;
  }
  return false;
}

// The space a decoration takes: its geometry as it stands there, with room for
// what bones may move. The size a model states is often not its true one (some
// say nothing, some the whole map), so it only serves while there is no model.
bool spaceOf(Byte* owner, const Byte* record, doodad::occlusion::Box& box) {
  const Byte* model = field<const Byte*>(record, 0x58);
  doodad::occlusion::Box own;
  if (model && decorations.geometry.of(model, own)) {
    box = {{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
    doodad::placed(record, own, box);
    if (field<uint32_t>(model, 0x94) & 0x10u)
      box.grow(0.1f * std::max({box.high[0] - box.low[0], box.high[1] - box.low[1], box.high[2] - box.low[2]}));
  } else {
    reinterpret_cast<Bounds>(base + doodadBounds)(owner, record, box.low, box.high);
  }
  if (!box.valid())
    return false;
  const float height = box.high[2] - box.low[2];
  if (height > decorations.tall && height <= Tallest)
    decorations.tall = height;
  return true;
}

// Another map: how high its decorations say they are.
bool readDecorations(Byte* owner) {
  const Byte* records = field<const Byte*>(owner, 0x14);
  const Byte* cells = field<const Byte*>(owner, 0x54);
  const uint32_t count = field<uint32_t>(owner, 0x10);
  const uint64_t squares = uint64_t(field<uint32_t>(owner, 0x5c)) * field<uint32_t>(owner, 0x60);
  if (!records || !cells || !count || count > 1048576u || !squares || squares > 65536u)
    return false;
  Decorations& all = decorations;
  if (all.records == records && all.cells == cells && all.count == count)
    return true;
  all.records = nullptr;
  all.geometry.clear();
  all.looked.assign(count, 0u);
  all.turn = 0u;
  all.tall = Tall;
  for (uint32_t i = 0; i < count; ++i) {
    const Byte* record = records + size_t(recordSize) * i;
    if (field<uint32_t>(record, 0) != i)
      continue;
    float low[3], high[3];
    reinterpret_cast<Bounds>(base + doodadBounds)(owner, record, low, high);
    const float height = high[2] - low[2];
    if (height > all.tall && height <= Tallest)
      all.tall = height;
  }
  all.records = records;
  all.cells = cells;
  all.count = count;
  return true;
}

void listDoodad(Byte* owner, uint32_t index) {
  const uint32_t count = field<uint32_t>(owner, 0x40);
  if (count + 1u > field<uint32_t>(owner, 0x3c)) { // by the game's own step
    const uint32_t step = std::max(field<uint32_t>(owner, 0x48), 64u);
    using Grow = void(__thiscall*)(Byte*, uint32_t);
    reinterpret_cast<Grow>(base + listGrow)(owner + 0x3c, (count / step + 1u) * step);
  }
  if (Byte* list = field<Byte*>(owner, 0x44)) {
    store(list, 4u * count, index);
    store(owner, 0x40, count + 1u);
  }
}

// The decorations whose shadow falls into the view though they stand outside
// join the list. The record's mark of being in view (0x84, 1) stays off: the
// game picks things under the cursor by it.
void keepDoodads(Byte* owner, const Byte* region) {
  if (!readDecorations(owner))
    return;
  Decorations& all = decorations;
  if (++all.turn == 0u) {
    std::fill(all.looked.begin(), all.looked.end(), 0u);
    all.turn = 1u;
  }
  doodad::occlusion::Box space;
  const uint32_t* listed = field<const uint32_t*>(owner, 0x44);
  const uint32_t seen = field<uint32_t>(owner, 0x40);
  if (seen > field<uint32_t>(owner, 0x3c) || (seen && !listed))
    return;
  for (uint32_t i = 0; i < seen; ++i) {
    if (listed[i] >= all.count)
      return;
    // Its true height, once.
    if (!all.looked[listed[i]])
      spaceOf(owner, all.records + size_t(recordSize) * listed[i], space);
    all.looked[listed[i]] = all.turn;
  }

  float box[6];
  std::memcpy(box, region, sizeof(box));
  for (float edge : box)
    if (!std::isfinite(edge))
      return;
  float rect[4] = {box[1], box[0], box[4], box[3]};
  sweep::GrowTowardSun(rect, scope.sun, all.tall, MostGrown);
  for (const LightAt& light : scope.lights)
    sweep::GrowToCircle(rect, light.at, light.range);
  using Square = int(__thiscall*)(Byte*, const float*, uint32_t*, uint32_t*);
  const auto square = reinterpret_cast<Square>(base + doodadSquare);
  const float from[3] = {rect[1], rect[0], 0.0f}, to[3] = {rect[3], rect[2], 0.0f};
  uint32_t c0, r0, c1, r1;
  square(owner, from, &c0, &r0);
  square(owner, to, &c1, &r1);
  const uint32_t columns = field<uint32_t>(owner, 0x5c), rows = field<uint32_t>(owner, 0x60);
  if (c1 >= columns || r1 >= rows)
    return;

  const sweep::Volume view{reinterpret_cast<const float*>(region + 0x58)};
  const Byte* table = field<const Byte*>(owner, 0);
  using Allowed = int(__thiscall*)(Byte*, const Byte*);
  using Create = int(__thiscall*)(Byte*, Byte*, uint32_t);
  const auto allowed = field<Allowed>(table, 0x10c);
  for (uint32_t r = r0; r <= r1; ++r) {
    for (uint32_t c = c0; c <= c1; ++c) {
      const Byte* cell = all.cells + 16u * (size_t(columns) * r + c);
      const uint32_t count = field<uint32_t>(cell, 4);
      const uint32_t* ids = field<const uint32_t*>(cell, 8);
      if (!ids || count > field<uint32_t>(cell, 0))
        continue;
      for (uint32_t i = 0; i < count; ++i) {
        const uint32_t index = ids[i];
        if (index >= all.count || all.looked[index] == all.turn)
          continue;
        all.looked[index] = all.turn;
        Byte* record = const_cast<Byte*>(all.records) + size_t(recordSize) * index;
        if (!allowed(owner, record) || !spaceOf(owner, record, space))
          continue;
        ++status.doodadsTested;
        if (view.touches(space.low, space.high)) {
          // The game, or our culling, has left it out on purpose, unless the
          // model says it is smaller than it is: the game then drops it, and
          // its shadow, while a part of it is still in the picture.
          doodad::occlusion::Box said;
          reinterpret_cast<Bounds>(base + doodadBounds)(owner, record, said.low, said.high);
          if (view.touches(said.low, said.high))
            continue;
        } else if (!shades(view, space)) {
          continue;
        }
        if (!field<const Byte*>(record, 0x58)) {
          if (!reinterpret_cast<Create>(base + doodadModel)(owner, record, 1u) || !spaceOf(owner, record, space) ||
              (!view.touches(space.low, space.high) && !shades(view, space)))
            continue;
        }
        store(record, 0x98, field<uint32_t>(owner, 0xa4)); // it is in use: its model stays
        listDoodad(owner, index);
        ++status.doodadsKept;
      }
    }
  }
}

double milliseconds();

extern "C" __attribute__((force_align_arg_pointer)) void __cdecl w1OffscreenDoodads(const Byte* region) {
  if (!scope.doodads)
    return;
  scope.doodads = false;
  Byte* owner = field<Byte*>(base, doodadsObject);
  // The same conditions as where the list is drawn (75AC10).
  if (!owner || field<Byte*>(owner, 0) != base + doodadsTable || field<uint32_t>(owner, 0x9c) || field<uint32_t>(owner, 0x8))
    return;
  const double from = milliseconds();
  try {
    keepDoodads(owner, region);
  } catch (const std::bad_alloc&) { }
  status.doodadMicros += uint64_t((milliseconds() - from) * 1000.0);
}

__attribute__((naked)) void viewWalkedStub() {
  __asm__ volatile(
    "leal -0x104(%ebp),%eax\n pushl %eax\n call _w1OffscreenDoodads\n addl $4,%esp\n"
    "jmp *_w1OffscreenDoodadsNext\n");
}

__attribute__((force_align_arg_pointer)) int __fastcall visit(Byte* sprite, Query* query) {
  if (!scope.active || !sprite ||
      (query->list != scope.lists[0] && query->list != scope.lists[1] && query->list != scope.lists[2]))
    return visitNext(sprite, query);
  sweep::Visited what;
  what.root = sprite == query->root;
  if (what.root) {
    Sphere game, drawn;
    if (!sphereOf(sprite, game, drawn))
      return visitNext(sprite, query);
    const sweep::Volume view{reinterpret_cast<const float*>(base + viewPlanes)};
    what.inView = view.touches(game.at, game.radius);
    if (!what.inView) {
      ++status.tested;
      what.shades = view.touches(drawn.at, drawn.radius) || shades(view, drawn.at, drawn.radius);
      what.inGameRect = sweep::InRect(scope.rect, game.at[0], game.at[1], RingMargin);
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
  sweep::GrowTowardSun(rect, scope.sun, scope.tall, MostGrown);
  const float more = scope.wide - Wide;
  rect[0] -= more;
  rect[1] -= more;
  rect[2] += more;
  rect[3] += more;
  for (const LightAt& light : scope.lights)
    sweep::GrowToCircle(rect, light.at, light.range);
  std::memcpy(world + 0x1d4, rect, sizeof(rect));
  const int result = gatherNext(world);
  std::memcpy(world + 0x1d4, scope.rect, sizeof(scope.rect));
  scope.active = false;
  scope.doodads = true; // 368859 comes next, for the same view
  ++status.active;
  status.micros += uint64_t((milliseconds() - from) * 1000.0);
  if (alternate)
    compare(frame, true, from);
  if ((status.active % 7200u) == 1u)
    Logger::info(str::format("WarVK shadows from outside the view: frames=", status.active, " outside=", status.tested,
        " kept=", status.kept, " passed=", status.passed, " gather=", status.micros / status.active, "us tall=", scope.tall, " wide=", scope.wide,
        "; decorations outside=", status.doodadsTested, " kept=", status.doodadsKept, " in ",
        status.doodadMicros / status.active, "us tall=", decorations.tall));
  return result;
}

const char* install() {
  base = reinterpret_cast<Byte*>(GetModuleHandleW(L"Game.dll"));
  if (!base || !IsGenuineRenderGameImage())
    return "not the verified 1.27a Game.dll";
  const auto same = [](unsigned at, const Byte* code, size_t bytes) { return !std::memcmp(base + at, code, bytes); };
  if (!same(gatherWorld, gatherCode, sizeof(gatherCode)) || !same(testSphere, sphereCode, sizeof(sphereCode)) ||
      !same(visitSprite, visitCode, sizeof(visitCode)) || !same(modelSphere, modelCode, sizeof(modelCode)) ||
      !same(viewWalked, viewCode, sizeof(viewCode)) || !same(doodadSquare, squareCode, sizeof(squareCode)) ||
      !same(doodadBounds, boundsCode, sizeof(boundsCode)) || !same(listGrow, growCode, sizeof(growCode)))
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
      {viewWalked, reinterpret_cast<void*>(viewWalkedStub), &w1OffscreenDoodadsNext},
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
