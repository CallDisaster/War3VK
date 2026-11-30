// Cube-shadow ownership across frames (war3_point_shadow_slots.h).
#include "../war3_point_shadow_slots.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using dxvk::war3::render::War3PointShadowSlotCandidate;
using dxvk::war3::render::War3PointShadowSlotConfig;
using dxvk::war3::render::War3PointShadowSlots;

namespace {

int g_failures = 0;

#define CHECK(cond)                                                       \
  do {                                                                    \
    if (!(cond)) {                                                        \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                       \
    }                                                                     \
  } while (0)

constexpr double kFrame = 1.0 / 60.0;

struct Scene {
  std::vector<War3PointShadowSlotCandidate> casters;
  War3PointShadowSlots slots;
  War3PointShadowSlotConfig config;

  void set(int32_t id, double score) {
    for (auto& caster : casters) {
      if (caster.id == id) {
        caster.score = score;
        return;
      }
    }
    casters.push_back({id, score});
  }

  void remove(int32_t id) {
    for (auto it = casters.begin(); it != casters.end(); ++it) {
      if (it->id == id) {
        casters.erase(it);
        return;
      }
    }
  }

  void frame(uint32_t capacity, double dt = kFrame) {
    // The manager sends casters best first.
    std::vector<War3PointShadowSlotCandidate> sorted = casters;
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const auto& a, const auto& b) {
                       return a.score > b.score;
                     });
    slots.update(sorted.data(), uint32_t(sorted.size()), capacity, dt, config);
  }

  void frames(uint32_t count, uint32_t capacity) {
    for (uint32_t i = 0u; i < count; ++i)
      frame(capacity);
  }

  int32_t owner(uint32_t index = 0u) const {
    return index < slots.slotCount() ? slots.slot(index).id : 0;
  }

  float weight(uint32_t index = 0u) const {
    return index < slots.slotCount() ? slots.slot(index).weight : -1.0f;
  }
};

// A new light with a free cube gets it at full weight.
void NewCasterTakesFreeCubeAtOnce() {
  Scene s;
  s.set(1, 1.0);
  s.frame(1u);
  CHECK(s.slots.slotCount() == 1u);
  CHECK(s.owner() == 1);
  CHECK(s.weight() == 1.0f);
}

// Within the hold ratio the owner keeps the cube for good.
void HoldRatioKeepsOwner() {
  Scene s;
  s.set(1, 1.0);
  s.frame(1u);
  s.set(2, 1.2);
  s.frames(120u, 1u);
  CHECK(s.owner() == 1);
  CHECK(s.weight() == 1.0f);
}

// A clearly better caster: the owner fades out, then the challenger fades in,
// and no weight ever jumps by more than one frame's step.
void HandOverFadesOutThenIn() {
  Scene s;
  s.set(1, 1.0);
  s.frame(1u);
  s.set(2, 2.0);  // was not a caster before this frame
  const double step = kFrame / s.config.fadeSeconds;
  float lastWeight = 1.0f;
  int32_t lastOwner = 1;
  bool sawOwnerTwo = false;
  for (uint32_t i = 0u; i < 60u; ++i) {
    s.frame(1u);
    const int32_t owner = s.owner();
    const float weight = s.weight();
    if (owner == lastOwner) {
      CHECK(std::fabs(weight - lastWeight) <= step + 1e-5);
    } else {
      // The cube changes hands only at weight 0 on both sides.
      CHECK(lastOwner == 1 && owner == 2);
      CHECK(lastWeight <= step + 1e-5);
      CHECK(weight == 0.0f);
      sawOwnerTwo = true;
    }
    lastOwner = owner;
    lastWeight = weight;
  }
  CHECK(sawOwnerTwo);
  CHECK(s.owner() == 2);
  CHECK(s.weight() == 1.0f);
}

// The challenger falls back during the fade-out: the owner fades back in.
void ReversalFadesOwnerBackIn() {
  Scene s;
  s.set(1, 1.0);
  s.frame(1u);
  s.set(2, 2.0);
  s.frames(6u, 1u);
  CHECK(s.owner() == 1);
  CHECK(s.slots.slot(0).leaving);
  const float low = s.weight();
  CHECK(low < 1.0f && low > 0.0f);
  s.set(2, 0.9);
  s.frame(1u);
  CHECK(!s.slots.slot(0).leaving);
  CHECK(s.weight() > low);
  s.frames(60u, 1u);
  CHECK(s.owner() == 1);
  CHECK(s.weight() == 1.0f);
}

// Once leaving, the owner keeps leaving while it is beaten at all.
void LeavingNeedsOnlyToBeBeaten() {
  Scene s;
  s.set(1, 1.0);
  s.frame(1u);
  s.set(2, 2.0);
  s.frames(3u, 1u);
  s.set(2, 1.1);  // inside the hold ratio, still better
  s.frames(60u, 1u);
  CHECK(s.owner() == 2);
}

// A removed owner frees its cube at once; a waiting caster that was on screen
// unshadowed fades in.
void RemovedOwnerFreesCube() {
  Scene s;
  s.set(1, 2.0);
  s.set(2, 1.0);
  s.frame(1u);
  CHECK(s.owner() == 1);
  s.frame(1u);
  s.remove(1);
  s.frame(1u);
  CHECK(s.owner() == 2);
  CHECK(s.weight() == 0.0f);
  s.frames(60u, 1u);
  CHECK(s.weight() == 1.0f);
}

// Enough cubes for everyone: nothing fades, and cube order stays put.
void NoCompetitionNoFade() {
  Scene s;
  s.set(1, 1.0);
  s.set(2, 3.0);
  s.frame(2u);
  CHECK(s.slots.slotCount() == 2u);
  const int32_t first = s.owner(0);
  s.set(1, 9.0);
  s.frames(30u, 2u);
  CHECK(s.owner(0) == first);
  CHECK(s.weight(0) == 1.0f && s.weight(1) == 1.0f);
}

// Fewer cubes after a settings change: the weakest owner goes at once.
void CapacityDropKeepsBest() {
  Scene s;
  s.set(1, 1.0);
  s.set(2, 3.0);
  s.frame(2u);
  s.frame(1u);
  CHECK(s.slots.slotCount() == 1u);
  CHECK(s.owner() == 2);
}

// holdRatio 1 and fadeSeconds 0 behave like the old per-frame ranking.
void InstantConfigIsOldRanking() {
  Scene s;
  s.config.holdRatio = 1.0;
  s.config.fadeSeconds = 0.0;
  s.set(1, 1.0);
  s.frame(1u);
  s.set(2, 1.01);
  s.frame(1u);
  CHECK(s.owner() == 2);
  CHECK(s.weight() == 1.0f);
  s.set(1, 1.02);
  s.frame(1u);
  CHECK(s.owner() == 1);
  CHECK(s.weight() == 1.0f);
}

// A long gap between updates moves a fade by at most kMaxStepSeconds.
void LongGapIsClamped() {
  Scene s;
  s.set(1, 1.0);
  s.frame(1u);
  s.set(2, 5.0);
  s.frame(1u, 10.0);
  CHECK(s.owner() == 1);
  CHECK(s.weight() > 0.0f);
}

// Two cubes, three casters: only the weakest owner is replaced.
void TwoCubesReplaceWeakest() {
  Scene s;
  s.set(1, 3.0);
  s.set(2, 2.0);
  s.set(3, 1.0);
  s.frame(2u);
  s.set(3, 10.0);
  s.frames(120u, 2u);
  CHECK(s.slots.ownsCube(1));
  CHECK(s.slots.ownsCube(3));
  CHECK(!s.slots.ownsCube(2));
}

} // namespace

int main() {
  NewCasterTakesFreeCubeAtOnce();
  HoldRatioKeepsOwner();
  HandOverFadesOutThenIn();
  ReversalFadesOwnerBackIn();
  LeavingNeedsOnlyToBeBeaten();
  RemovedOwnerFreesCube();
  NoCompetitionNoFade();
  CapacityDropKeepsBest();
  InstantConfigIsOldRanking();
  LongGapIsClamped();
  TwoCubesReplaceWeakest();
  if (g_failures != 0) {
    std::fprintf(stderr, "%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("war3_point_shadow_slots_test: all passed\n");
  return 0;
}
