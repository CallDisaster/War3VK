#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace dxvk::war3::render {

// Which shadow-casting point lights own the cube shadows, kept from frame to
// frame.
//
// War3LightManager ranks the lights every frame by importance from the camera,
// and the receiver gives its cubes to the first N casters (N = 1 by default).
// When that order changed, the light that lost its cube was drawn without a
// shadow from that very frame on: its light went through everything that had
// shadowed it, as one sudden bright patch. The m2m test map shows it: a probe
// light took the warm light's only cube.
//
// This keeps the owners and hands a cube over in two fades instead:
//  - a caster takes an owner's place only when its score beats the owner's by
//    holdRatio, so two nearly equal lights don't trade the cube back and forth;
//  - the owner keeps its cube while its shadow fades out over fadeSeconds;
//  - when the fade reaches 0 the cube goes to the best waiting caster, whose
//    shadow fades in over fadeSeconds;
//  - if the challenger stops beating the owner during the fade-out, the owner
//    fades back in.
// No extra cube is needed: a cube only changes hands at weight 0.
// A light that was not a caster in the previous update (new light, or its
// shadow just switched on) gets a free cube at full weight, because nothing on
// screen shows it unshadowed yet. A removed owner frees its cube at once.
//
// holdRatio = 1 and fadeSeconds = 0 give the old per-frame ranking.
// Standard library only, so the lighting core can take it unchanged.

struct War3PointShadowSlotCandidate {
  int32_t id = 0;
  double score = 0.0;
};

struct War3PointShadowSlotConfig {
  double holdRatio = 1.25;
  double fadeSeconds = 0.35;
};

class War3PointShadowSlots {
public:
  static constexpr uint32_t kMaxSlots = 4u;
  static constexpr uint32_t kMaxCandidates = 16u;
  // A paused or skipped pass must not jump a fade to its end in one update.
  static constexpr double kMaxStepSeconds = 0.1;

  struct Slot {
    int32_t id = 0;
    float weight = 0.0f;
    bool leaving = false;
  };

  void reset() {
    *this = War3PointShadowSlots();
  }

  /**
   * \param casters every shadow-casting light of this frame; ids unique
   * \param capacity how many cubes the receiver can use this frame
   * \param dtSeconds time since the previous update
   * Afterwards slot(0 .. slotCount()-1) are the cube owners in cube order.
   * slotCount() == min(capacity, casterCount, kMaxSlots).
   */
  void update(const War3PointShadowSlotCandidate* casters,
              uint32_t casterCount, uint32_t capacity, double dtSeconds,
              const War3PointShadowSlotConfig& config) {
    casterCount = std::min(casterCount, kMaxCandidates);
    capacity = std::min(capacity, kMaxSlots);
    if (!(dtSeconds >= 0.0))
      dtSeconds = 0.0;
    dtSeconds = std::min(dtSeconds, kMaxStepSeconds);
    const bool instant = !(config.fadeSeconds > 0.0);
    const double step = instant ? 1.0 : dtSeconds / config.fadeSeconds;
    const double holdRatio =
        config.holdRatio >= 1.0 ? config.holdRatio : 1.0;

    const auto casterIndex = [&](int32_t id) -> int32_t {
      for (uint32_t i = 0u; i < casterCount; ++i) {
        if (casters[i].id == id)
          return int32_t(i);
      }
      return -1;
    };
    const auto scoreOf = [&](const Slot& slot) {
      return casters[casterIndex(slot.id)].score;
    };
    const auto eraseSlot = [&](uint32_t index) {
      for (uint32_t i = index + 1u; i < m_slotCount; ++i)
        m_slots[i - 1u] = m_slots[i];
      m_slots[--m_slotCount] = Slot();
    };

    // Owners that are gone or no longer cast give their cube up at once.
    for (uint32_t i = 0u; i < m_slotCount;) {
      if (casterIndex(m_slots[i].id) < 0)
        eraseSlot(i);
      else
        ++i;
    }
    // Fewer cubes than owners (a setting changed): the weakest go at once.
    while (m_slotCount > capacity) {
      uint32_t weakest = 0u;
      for (uint32_t i = 1u; i < m_slotCount; ++i) {
        if (scoreOf(m_slots[i]) <= scoreOf(m_slots[weakest]))
          weakest = i;
      }
      eraseSlot(weakest);
    }

    // Waiting casters, best first. The manager already sends them best first;
    // the stable sort only guards that.
    std::array<uint32_t, kMaxCandidates> waiting = {};
    uint32_t waitingCount = 0u;
    for (uint32_t i = 0u; i < casterCount; ++i) {
      if (!ownsCube(casters[i].id))
        waiting[waitingCount++] = i;
    }
    std::stable_sort(waiting.begin(), waiting.begin() + waitingCount,
                     [&](uint32_t a, uint32_t b) {
                       return casters[a].score > casters[b].score;
                     });

    // Pair the weakest owners with the strongest waiting casters. An owner
    // starts to leave when beaten by holdRatio, and stays leaving while it is
    // still beaten at all.
    std::array<uint32_t, kMaxSlots> owners = {};
    for (uint32_t i = 0u; i < m_slotCount; ++i)
      owners[i] = i;
    std::stable_sort(owners.begin(), owners.begin() + m_slotCount,
                     [&](uint32_t a, uint32_t b) {
                       return scoreOf(m_slots[a]) < scoreOf(m_slots[b]);
                     });
    std::array<bool, kMaxSlots> leaving = {};
    for (uint32_t j = 0u; j < m_slotCount && j < waitingCount; ++j) {
      const Slot& owner = m_slots[owners[j]];
      const double ratio = owner.leaving ? 1.0 : holdRatio;
      leaving[owners[j]] = casters[waiting[j]].score > ratio * scoreOf(owner);
    }

    for (uint32_t i = 0u; i < m_slotCount; ++i)
      m_slots[i].leaving = leaving[i];
    for (uint32_t i = 0u; i < m_slotCount;) {
      Slot& slot = m_slots[i];
      const double weight =
          double(slot.weight) + (slot.leaving ? -step : step);
      slot.weight = float(std::clamp(weight, 0.0, 1.0));
      if (slot.leaving && slot.weight <= 0.0f)
        eraseSlot(i);
      else
        ++i;
    }

    // Free cubes go to the best waiting casters.
    for (uint32_t j = 0u; j < waitingCount && m_slotCount < capacity; ++j) {
      const War3PointShadowSlotCandidate& caster = casters[waiting[j]];
      Slot slot = {};
      slot.id = caster.id;
      slot.weight = instant || !wasCaster(caster.id) ? 1.0f : 0.0f;
      m_slots[m_slotCount++] = slot;
    }

    m_previousCasterCount = casterCount;
    for (uint32_t i = 0u; i < casterCount; ++i)
      m_previousCasters[i] = casters[i].id;
  }

  uint32_t slotCount() const {
    return m_slotCount;
  }

  const Slot& slot(uint32_t index) const {
    return m_slots[index];
  }

  bool ownsCube(int32_t id) const {
    for (uint32_t i = 0u; i < m_slotCount; ++i) {
      if (m_slots[i].id == id)
        return true;
    }
    return false;
  }

private:
  bool wasCaster(int32_t id) const {
    for (uint32_t i = 0u; i < m_previousCasterCount; ++i) {
      if (m_previousCasters[i] == id)
        return true;
    }
    return false;
  }

  std::array<Slot, kMaxSlots> m_slots = {};
  uint32_t m_slotCount = 0u;
  std::array<int32_t, kMaxCandidates> m_previousCasters = {};
  uint32_t m_previousCasterCount = 0u;
};

} // namespace dxvk::war3::render
