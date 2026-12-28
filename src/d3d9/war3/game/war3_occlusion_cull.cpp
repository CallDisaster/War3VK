#include "war3_occlusion_cull.h"

#ifdef _WIN64
namespace dxvk::war3::game {
void InstallOcclusionCull() { }
void OcclusionBeginFrame(uint32_t, bool, const OcclusionLight*, uint32_t) { }
void OcclusionWorldChanged() { }
bool OcclusionLooks() { return false; }
const OcclusionStatus& QueryOcclusionStatus() {
  static const OcclusionStatus none;
  return none;
}
}
#else
#include "war3_geoset_rings.h"
#include "../core/war3_memory.h"
#include "../platform/war3_occlusion_block.h"
#include "../../../util/log/log.h"
#include "../../../util/util_string.h"

#include <MinHook.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <unordered_map>
#include <vector>

// The naked stubs jump through these by their C names (see war3_far_doodads.cpp).
extern "C" {
void* w1OcclusionSectorsNext = nullptr;
void* w1OcclusionDoodadNext = nullptr;
}

namespace dxvk::war3::game {
namespace {
using Byte = uint8_t;
namespace occlusion = warvk::occlusion;
template<typename T> T field(const Byte* p, unsigned offset) {
  T value;
  std::memcpy(&value, p + offset, sizeof(value));
  return value;
}

// 721B70 walks the ground's sectors and lists the visible ones; the hook is
// its common end. 75DDF0 walks the doodads; the hook is behind its view test,
// where a refusal goes the way of everything outside the view.
constexpr unsigned sectorsEnd = 0x721cbb;
constexpr unsigned doodadTested = 0x75dfeb;
constexpr Byte sectorsCode[] = {0xff, 0x87, 0x40, 0x09, 0x00, 0x00, 0x5f, 0x5e, 0x5b, 0x8b, 0xe5, 0x5d, 0xc2, 0x04, 0x00};
constexpr Byte doodadCode[] = {0x85, 0xc0, 0x0f, 0x84, 0x7f, 0x00, 0x00, 0x00, 0x83, 0x8e, 0x84, 0x00, 0x00, 0x00, 0x01};

constexpr uint32_t MaxAge = 12u; // frames

// From above hardly anything stands behind something else, and the pictures
// and the tests cost a little all the same. After a second of finding less
// than makes up for them, one look in sixteen frames is enough: pictures are
// asked for in its first frames and one frame is tested with them.
constexpr uint32_t Worth = 24u;      // things left out of a frame
constexpr uint32_t Patience = 60u;   // frames
constexpr uint32_t Nap = 16u, NapAsks = 4u, NapTests = 6u;

// The true size of a model, from the vertices of its geometry: one model in
// nine reaches past the size it states, some by hundreds of units.
class GeometryBoxes {
public:
  void clear() { m_boxes.clear(); }

  // The union over the model's geometry, in its own space.
  bool of(const Byte* model, occlusion::Box& box) {
    const uint32_t count = field<uint32_t>(model, 0x0c);
    const Byte* const* parts = field<const Byte* const*>(model, 0x10);
    if (!count || count > 256u || !parts)
      return false;
    box = {{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
    for (uint32_t i = 0; i < count; ++i) {
      const Byte* data = parts[i] ? field<const Byte*>(parts[i], 0x0c) : nullptr;
      const occlusion::Box* one = data ? geometry(data) : nullptr;
      if (!one)
        return false;
      for (int a = 0; a < 3; ++a) {
        box.low[a] = std::min(box.low[a], one->low[a]);
        box.high[a] = std::max(box.high[a], one->high[a]);
      }
    }
    return true;
  }

private:
  using Ends = std::array<float, 6>; // the first and the last vertex
  struct Known {
    const float* vertices = nullptr;
    uint32_t count = 0;
    bool good = false;
    Ends ends = {};
    occlusion::Box box = {};
  };
  static Ends ends(const float* vertices, uint32_t count) {
    Ends e;
    std::memcpy(e.data(), vertices, 12u);
    std::memcpy(e.data() + 3, vertices + 3u * size_t(count - 1u), 12u);
    return e;
  }
  const occlusion::Box* geometry(const Byte* data) {
    const uint32_t count = field<uint32_t>(data, 0x0c);
    const float* vertices = field<const float*>(data, 0x10);
    if (!count || count > 65536u || !vertices)
      return nullptr;
    Known& known = m_boxes[data];
    // Freed memory may hold another model's geometry by now.
    if (known.vertices == vertices && known.count == count &&
        (!known.good || !std::memcmp(ends(vertices, count).data(), known.ends.data(), sizeof(Ends))))
      return known.good ? &known.box : nullptr;
    known = {};
    known.vertices = vertices;
    known.count = count;
    if (!IsReadableRangeFast(const_cast<float*>(vertices), size_t(count) * 12u))
      return nullptr;
    occlusion::Box box = {{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
    bool finite = true;
    for (uint32_t v = 0; v < count; ++v)
      for (int a = 0; a < 3; ++a) {
        const float at = vertices[3u * size_t(v) + size_t(a)];
        finite &= std::isfinite(at);
        box.low[a] = std::min(box.low[a], at);
        box.high[a] = std::max(box.high[a], at);
      }
    known.box = box;
    known.ends = ends(vertices, count);
    known.good = finite;
    return known.good ? &known.box : nullptr;
  }
  std::unordered_map<const Byte*, Known> m_boxes;
};

struct Culling {
  occlusion::Reader reader;
  occlusion::View view;
  std::vector<OcclusionLight> lights;
  GeometryBoxes geometry;
  uint32_t frame = 0, firstFrame = 0, alternate = 0;
  uint32_t left = 0, idle = 0;     // left out of this frame; frames with less than Worth
  bool allowed = false, looks = false;
  bool answered = false;           // the picture was asked for this view
  bool ready = false;
  float matrix[16] = {};
  float floor = INFINITY;          // the lowest ground seen in this world
};
Culling* g = nullptr;
OcclusionStatus status;

// The frustum's region: 0x18 is world to clip (6EE550).
bool begin(const Byte* region) {
  if (!g || !g->allowed || !region || !std::isfinite(g->floor))
    return false;
  float matrix[16];
  std::memcpy(matrix, region + 0x18, sizeof(matrix));
  if (g->answered && !std::memcmp(matrix, g->matrix, sizeof(matrix)))
    return g->ready;
  LARGE_INTEGER from, to, frequency;
  QueryPerformanceCounter(&from);
  g->answered = true;
  std::memcpy(g->matrix, matrix, sizeof(matrix));
  g->reader.read(g->view);
  const uint32_t of = g->view.hasPicture() ? g->view.picture().frame : 0u;
  const bool fresh = g->view.hasPicture() && of >= g->firstFrame && g->frame - of <= MaxAge;
  g->ready = fresh && g->view.prepare(matrix, g->floor);
  QueryPerformanceCounter(&to);
  QueryPerformanceFrequency(&frequency);
  status.prepareMicros += uint64_t((to.QuadPart - from.QuadPart) * 1000000 / frequency.QuadPart);
  status.frames += g->ready ? 1u : 0u;
  status.framesMoved += g->ready && g->view.cameraMoved() ? 1u : 0u;
  status.framesStale += g->view.hasPicture() && !fresh ? 1u : 0u;
  return g->ready;
}

// A light of the map that throws shadows also throws those of hidden things.
bool lit(const occlusion::Box& box) {
  for (const OcclusionLight& light : g->lights) {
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

bool hidden(const occlusion::Box& box, unsigned kind) {
  using Seen = occlusion::View::Seen;
  const Seen seen = g->view.look(box);
  unsigned why = 3u;
  if (seen == Seen::Shadow)
    why = 1u;
  else if (seen == Seen::Reflection)
    why = 2u;
  else if (seen != Seen::Nothing)
    why = 0u;
  else if (!lit(box)) {
    ++g->left;
    return true;
  }
  ++status.stayed[kind][why];
  return false;
}

extern "C" __attribute__((force_align_arg_pointer)) void __cdecl w1OcclusionSectors(Byte* terrain, const Byte* region) {
  if (!g || !g->allowed)
    return;
  const uint32_t capacity = field<uint32_t>(terrain, 0x10c), count = field<uint32_t>(terrain, 0x110);
  Byte** list = field<Byte**>(terrain, 0x114);
  if (!count || !list || count > capacity || count > 65536u)
    return;
  for (uint32_t i = 0; i < count; ++i) {
    const float low = field<float>(list[i], 0x40);
    if (std::isfinite(low))
      g->floor = std::min(g->floor, low);
  }
  if (!begin(region))
    return;
  uint32_t kept = 0;
  for (uint32_t i = 0; i < count; ++i) {
    Byte* sector = list[i];
    // As the game tests it (726430): its square and 128 around it; the
    // heights include the water's.
    occlusion::Box box;
    for (int a = 0; a < 2; ++a) {
      const float at = field<float>(sector, 0x38u + 4u * unsigned(a));
      box.low[a] = at - 128.0f;
      box.high[a] = at + 512.0f + 128.0f;
    }
    box.low[2] = field<float>(sector, 0x40);
    box.high[2] = field<float>(sector, 0x44) + 16.0f;
    if (hidden(box, 0u))
      continue;
    list[kept++] = sector;
  }
  status.sectors += count;
  status.sectorsHidden += count - kept;
  std::memcpy(terrain + 0x110, &kept, sizeof(kept));
}

// Grows `box` by a box of the model, turned and moved by the record's matrix.
void placed(const Byte* record, const occlusion::Box& own, occlusion::Box& box) {
  for (int a = 0; a < 3; ++a) {
    float low = field<float>(record, 0x28u + 36u + 4u * unsigned(a)), high = low;
    for (int r = 0; r < 3; ++r) {
      const float m = field<float>(record, 0x28u + 12u * unsigned(r) + 4u * unsigned(a));
      const float x = m * own.low[r], y = m * own.high[r];
      low += std::min(x, y);
      high += std::max(x, y);
    }
    box.low[a] = std::min(box.low[a], low);
    box.high[a] = std::max(box.high[a], high);
  }
}

extern "C" __attribute__((force_align_arg_pointer)) int __cdecl w1OcclusionDoodad(const Byte*, const Byte* record,
    const float* low, const float* high, const Byte* region) {
  if (!begin(region))
    return 1;
  ++status.doodads;
  const Byte* model = field<const Byte*>(record, 0x58);
  if (!model || field<uint32_t>(record, 0x160) != 0u) { // effects are attached
    ++status.stayed[1][4];
    return 1;
  }
  // Its geometry as it stands there. Bones move that of a complex model, so
  // the size it states counts too, and for one without readable geometry only
  // that does; both with something to spare.
  const bool complex = (field<uint32_t>(model, 0x94) & 0x10u) != 0u;
  occlusion::Box own;
  bool known = false;
  try {
    known = g->geometry.of(model, own);
  } catch (...) { }
  occlusion::Box box = {{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
  if (known)
    placed(record, own, box);
  if (!known || complex) {
    std::memcpy(own.low, record + 0x74, sizeof(own.low));
    std::memcpy(own.high, record + 0x68, sizeof(own.high));
    placed(record, own, box);
    for (int a = 0; a < 3; ++a) {
      box.low[a] = std::min(box.low[a], low[a]);
      box.high[a] = std::max(box.high[a], high[a]);
    }
  }
  const float size = std::max({box.high[0] - box.low[0], box.high[1] - box.low[1], box.high[2] - box.low[2]});
  box.grow(known && !complex ? std::max(8.0f, 0.1f * size) : std::max(16.0f, 0.15f * size));
  if (complex) { // it may have parts of its own
    if (field<uint32_t>(model, 0xb8) != 0u) { // lights: they shine on what is seen
      ++status.stayed[1][4];
      return 1;
    }
    const uint32_t parts = field<uint32_t>(model, 0xdc) + field<uint32_t>(model, 0xe8) + field<uint32_t>(model, 0xf4) +
        field<uint32_t>(model, 0xc4); // both kinds of particles, ribbons, attached models
    if (parts) {
      box.grow(256.0f);
      box.high[2] += 256.0f;
    }
  }
  if (!hidden(box, 1u))
    return 1;
  ++status.doodadsHidden;
  return 0;
}

__attribute__((naked)) void sectorsStub() {
  __asm__ volatile(
    "pushl 8(%ebp)\n pushl %edi\n call _w1OcclusionSectors\n addl $8,%esp\n"
    "jmp *_w1OcclusionSectorsNext\n");
}

// EAX is the game's answer, EDI the owner, ESI the record.
__attribute__((naked)) void doodadStub() {
  __asm__ volatile(
    "testl %eax,%eax\n jz 1f\n"
    "leal -0x20(%ebp),%ecx\n leal -0x2c(%ebp),%edx\n"
    "pushl 8(%ebp)\n pushl %ecx\n pushl %edx\n pushl %esi\n pushl %edi\n"
    "call _w1OcclusionDoodad\n addl $20,%esp\n"
    "1: jmp *_w1OcclusionDoodadNext\n");
}

const char* install() {
  auto* base = reinterpret_cast<Byte*>(GetModuleHandleW(L"Game.dll"));
  if (!base || !IsGenuineRenderGameImage())
    return "not the verified 1.27a Game.dll";
  if (std::memcmp(base + sectorsEnd, sectorsCode, sizeof(sectorsCode)) ||
      std::memcmp(base + doodadTested, doodadCode, sizeof(doodadCode)))
    return "the game's code differs";
  auto next = std::unique_ptr<Culling>(new (std::nothrow) Culling);
  if (!next || !next->reader.create())
    return "no memory for the pictures";
  const auto initialized = MH_Initialize();
  if (initialized != MH_OK && initialized != MH_ERROR_ALREADY_INITIALIZED)
    return "hooks";
  if (MH_CreateHook(base + sectorsEnd, reinterpret_cast<void*>(sectorsStub), &w1OcclusionSectorsNext) != MH_OK)
    return "hook of the sectors";
  if (MH_CreateHook(base + doodadTested, reinterpret_cast<void*>(doodadStub), &w1OcclusionDoodadNext) != MH_OK) {
    MH_RemoveHook(base + sectorsEnd);
    return "hook of the doodads";
  }
  if (MH_EnableHook(base + sectorsEnd) != MH_OK || MH_EnableHook(base + doodadTested) != MH_OK) {
    MH_RemoveHook(base + sectorsEnd);
    MH_RemoveHook(base + doodadTested);
    return "hooks not enabled";
  }
  g = next.release(); // as long as the process: the stubs stay
  return nullptr;
}
} // namespace

void InstallOcclusionCull() {
  static bool done = false;
  if (done)
    return;
  done = true;
  const char* value = std::getenv("WARVK_OCCLUSION_CULL");
  const int mode = value ? std::atoi(value) : 1;
  if (mode <= 0)
    return;
  const char* refused = "exception";
  try {
    refused = install();
  } catch (...) { }
  if (refused) {
    Logger::warn(std::string("WarVK occlusion culling: off, ") + refused);
    return;
  }
  g->alternate = mode > 1 ? uint32_t(mode) : 0u;
  status.installed = true;
  Logger::info("WarVK occlusion culling: ready");
}

void OcclusionBeginFrame(uint32_t frame, bool allowed, const OcclusionLight* lights, uint32_t count) {
  if (!g)
    return;
  g->frame = frame;
  if (g->ready)
    g->idle = g->left < Worth ? g->idle + 1u : 0u;
  g->left = 0u;
  const bool wanted = allowed && (!g->alternate || ((frame / g->alternate) & 1u));
  const bool rests = g->idle >= Patience;
  const uint32_t turn = frame % Nap;
  g->allowed = wanted && (!rests || turn == NapTests);
  // The host is up to three frames behind when it reads this.
  g->looks = wanted && (!rests || turn < NapAsks || turn + 3u >= Nap);
  g->answered = g->ready = false;
  g->reader.want(wanted && (!rests || turn < NapAsks));
  status.framesRested += wanted && rests ? 1u : 0u;
  try {
    g->lights.assign(lights, lights + count);
  } catch (...) {
    g->allowed = false;
  }
  if ((frame % 1800u) == 0u && status.frames) {
    Logger::info(str::format("WarVK occlusion culling: frames=", status.frames, " moved=", status.framesMoved,
        " stale=", status.framesStale, " rested=", status.framesRested, " sectors=", status.sectorsHidden, "/", status.sectors,
        " doodads=", status.doodadsHidden, "/", status.doodads,
        " prepare=", status.prepareMicros / status.frames, "us"));
    for (unsigned k = 0; k < 2; ++k) {
      const auto& n = status.stayed[k];
      Logger::info(str::format("WarVK occlusion culling: ", k ? "doodads" : "sectors", " kept: box=", n[0],
          " shadow=", n[1], " reflection=", n[2], " light=", n[3], " parts=", n[4]));
    }
  }
}

void OcclusionWorldChanged() {
  if (!g)
    return;
  g->view.clear();
  g->geometry.clear();
  g->firstFrame = g->frame + 1u;
  g->floor = INFINITY;
  g->answered = g->ready = false;
  g->left = g->idle = 0u;
}

bool OcclusionLooks() { return g && g->looks; }

const OcclusionStatus& QueryOcclusionStatus() { return status; }

} // namespace dxvk::war3::game
#endif
