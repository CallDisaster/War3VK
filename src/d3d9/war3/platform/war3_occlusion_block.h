// war3_occlusion_block.h - the depth grid on its way from the host to the game
//
// The game creates the block (Local\WarVKOcclusion-<game pid>) and says
// whether it wants pictures; the host opens it by the process id its pipe
// authenticated and fills the slots in turn. Nobody waits: a reader that meets
// a slot being written keeps the picture it has.
#pragma once

#include "war3_occlusion_view.h"

#include <cstddef>
#include <cwchar>
#include <windows.h>

namespace warvk::occlusion {

constexpr uint32_t Magic = 0x434f4b57u; // "WKOC"
constexpr uint32_t Version = 2u;
constexpr uint32_t SlotCount = 3u;

struct Slot {
  volatile LONG sequence;  // odd while the host writes
  uint32_t reserved[3];
  Picture picture;
  float cells[GridCells];
  float water[GridCells]; // with Picture::mirror 2
};

struct Block {
  uint32_t magic, version, bytes, gamePid;
  volatile LONG wanted;    // the game: pictures are used
  volatile LONG newest;    // the host: slot + 1 of the last picture, 0 before the first
  uint32_t reserved[10];
  Slot slots[SlotCount];
};
static_assert(offsetof(Block, slots) == 64u);

inline void BlockName(wchar_t* out, size_t chars, DWORD pid) {
  std::swprintf(out, chars, L"Local\\WarVKOcclusion-%lu", static_cast<unsigned long>(pid));
}

// The game's end. The mapping lives as long as the process.
class Reader {
public:
  bool create() {
    if (m_block)
      return true;
    wchar_t name[64];
    const DWORD pid = GetCurrentProcessId();
    BlockName(name, 64, pid);
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, DWORD(sizeof(Block)), name);
    if (!mapping)
      return false;
    auto* block = static_cast<Block*>(MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(Block)));
    if (!block) {
      CloseHandle(mapping);
      return false;
    }
    block->version = Version;
    block->bytes = uint32_t(sizeof(Block));
    block->gamePid = pid;
    MemoryBarrier();
    block->magic = Magic;
    m_block = block;
    return true;
  }
  void want(bool wanted) {
    if (m_block && (m_block->wanted != 0) != wanted)
      InterlockedExchange(&m_block->wanted, wanted ? 1 : 0);
  }
  // A picture newer than the last one, into the view.
  bool read(View& view) {
    if (!m_block)
      return false;
    const LONG newest = InterlockedCompareExchange(&m_block->newest, 0, 0);
    if (newest < 1 || newest > LONG(SlotCount))
      return false;
    Slot& slot = m_block->slots[newest - 1];
    const LONG sequence = InterlockedCompareExchange(&slot.sequence, 0, 0);
    if ((sequence & 1) || (newest == m_last && sequence == m_lastSequence))
      return false;
    Picture picture;
    std::memcpy(&picture, &slot.picture, sizeof(picture));
    if (picture.width > GridWidth || picture.height > GridMaxHeight)
      return false;
    const size_t bytes = size_t(picture.width) * picture.height * sizeof(float);
    std::memcpy(view.cells(), slot.cells, bytes);
    if (picture.mirror == 2u)
      std::memcpy(view.waterCells(), slot.water, bytes);
    MemoryBarrier();
    if (sequence != InterlockedCompareExchange(&slot.sequence, 0, 0)) {
      view.clear(); // its cells are mixed now
      return false;
    }
    m_last = newest;
    m_lastSequence = sequence;
    return view.accept(picture);
  }

private:
  Block* m_block = nullptr;
  LONG m_last = 0, m_lastSequence = 0;
};

// The host's end.
class Writer {
public:
  Writer() = default;
  Writer(const Writer&) = delete;
  ~Writer() {
    if (m_block)
      UnmapViewOfFile(m_block);
  }
  bool open(DWORD pid) {
    if (m_block || !pid)
      return m_block != nullptr;
    wchar_t name[64];
    BlockName(name, 64, pid);
    HANDLE mapping = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, name);
    if (!mapping)
      return false;
    auto* block = static_cast<Block*>(MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(Block)));
    CloseHandle(mapping);
    if (block && (block->magic != Magic || block->version != Version || block->bytes != sizeof(Block) ||
                  block->gamePid != pid)) {
      UnmapViewOfFile(block);
      block = nullptr;
    }
    m_block = block;
    return m_block != nullptr;
  }
  bool wanted() const { return m_block && m_block->wanted != 0; }
  void write(const Picture& picture, const float* cells, const float* water) {
    if (!m_block || picture.width > GridWidth || picture.height > GridMaxHeight)
      return;
    const uint32_t next = m_next++ % SlotCount;
    Slot& slot = m_block->slots[next];
    InterlockedIncrement(&slot.sequence);
    std::memcpy(&slot.picture, &picture, sizeof(picture));
    const size_t bytes = size_t(picture.width) * picture.height * sizeof(float);
    std::memcpy(slot.cells, cells, bytes);
    if (picture.mirror == 2u)
      std::memcpy(slot.water, water, bytes);
    MemoryBarrier();
    InterlockedIncrement(&slot.sequence);
    InterlockedExchange(&m_block->newest, LONG(next + 1u));
  }

private:
  Block* m_block = nullptr;
  uint32_t m_next = 0;
};

} // namespace warvk::occlusion
