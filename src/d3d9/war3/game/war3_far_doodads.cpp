#include "war3_far_doodads.h"
#ifdef _WIN64
namespace dxvk::war3::game {
bool SetFarTypes(const FarTypes&) { return false; }
void ResetFarTypes() {}
}
#else
#include "war3_geoset_rings.h"
#include "../../../util/log/log.h"
#include "../../../util/util_string.h"

#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

// The naked stubs below jump through these by their C names. GCC gives a
// variable in an unnamed namespace a mangled local name even under extern
// "C" (clang keeps the C name), so they stay outside it.
extern "C" {
void* w1FarEnd=nullptr;
void* w1FarGate=nullptr;
void* w1FarMark=nullptr;
}

namespace dxvk::war3::game {
namespace {
using Byte=uint8_t;
template<typename T> T& field(Byte* p,unsigned offset) { return *reinterpret_cast<T*>(p+offset); }
struct Cell { unsigned capacity,count; const unsigned* ids; unsigned grow; };
struct Instance { unsigned index,code,creation,cell,slot; bool nativeVisited; };
static_assert(sizeof(Cell)==16 && sizeof(Instance)==24);
struct Registration {
  FarTypes types;
  std::atomic<DWORD> thread{0};
  std::atomic<bool> live{true};
  Byte* records=nullptr;
  Cell* cells=nullptr;
  unsigned count=0;
  std::vector<Instance> instances;
};
std::shared_ptr<Registration> registration;
std::mutex setup;
Byte* base=nullptr;
using Scan=void (__thiscall*)(Byte*,void*);
Scan original=nullptr;
struct Visit { Registration* reg; Byte* owner; size_t cursor; };
thread_local Visit* current=nullptr;
constexpr unsigned enter=0x75ddf0, mark=0x75df1b, finish=0x75e0a9;

bool refresh(Registration& reg,Byte* owner) {
  auto* records=field<Byte*>(owner,0x14);
  auto* cells=field<Cell*>(owner,0x54);
  unsigned count=field<unsigned>(owner,0x10);
  uint64_t cellCount=uint64_t(field<unsigned>(owner,0x5c))*field<unsigned>(owner,0x60);
  if (!records || !cells || !count || !cellCount || cellCount>65536 || count>1048576) return false;
  if (reg.records==records && reg.cells==cells && reg.count==count) return true;
  // Index once on the native traversal thread. A live native cell membership
  // is required even when the record remains allocated after removal.
  std::vector<Instance> next;
  for (unsigned i=0;i<count;++i) {
    Byte* r=records+0x188*i;
    unsigned code=field<unsigned>(r,4);
    if (reg.types.contains(code) && field<unsigned>(r,0)==i)
      next.push_back({i,code,field<unsigned>(r,0x158),UINT32_MAX,0,false});
  }
  for (unsigned c=0;c<cellCount && !next.empty();++c) {
    const auto& cell=cells[c];
    if (cell.count>cell.capacity || (cell.count && !cell.ids)) return false;
    for (unsigned j=0;j<cell.count;++j) {
      auto it=std::lower_bound(next.begin(),next.end(),cell.ids[j],
          [](const Instance& a,unsigned i){return a.index<i;});
      if (it!=next.end() && it->index==cell.ids[j] && it->cell==UINT32_MAX) {
        it->cell=c;
        it->slot=j;
      }
    }
  }
  reg.instances.swap(next);
  reg.records=records; reg.cells=cells; reg.count=count;
  Logger::info(str::format("WarVK far doodads: instances=",reg.instances.size(),
      " indexBytes=",reg.instances.capacity()*sizeof(Instance)," registryBytes=",sizeof(reg)));
  return true;
}

Byte* liveRecord(Registration& reg,Byte* owner,Instance& id,bool findLateMember=false) {
  if (reg.records!=field<Byte*>(owner,0x14) || reg.cells!=field<Cell*>(owner,0x54) ||
      id.index>=field<unsigned>(owner,0x10))
    return nullptr;
  auto* r=reg.records+0x188*id.index;
  if (field<unsigned>(r,0)!=id.index || field<unsigned>(r,4)!=id.code ||
      field<unsigned>(r,0x158)!=id.creation) return nullptr;
  const uint64_t cellCount=uint64_t(field<unsigned>(owner,0x5c))*field<unsigned>(owner,0x60);
  if (!cellCount || cellCount>65536) return nullptr;
  // Registration may precede native insertion into a partially populated map.
  // Only never-anchored instances advance this bounded cursor. Removing an
  // already anchored object never starts another whole-world lookup.
  if (findLateMember && id.cell==UINT32_MAX) {
    const unsigned probes=std::min<unsigned>(32,unsigned(cellCount));
    for (unsigned k=0;k<probes;++k) {
      unsigned cell=id.slot%unsigned(cellCount);
      id.slot=cell+1;
      const auto& candidate=reg.cells[cell];
      if (!candidate.ids || candidate.count>candidate.capacity) continue;
      const auto* end=candidate.ids+candidate.count;
      const auto* found=std::find(candidate.ids,end,id.index);
      if (found!=end) {
        id.cell=cell; id.slot=unsigned(found-candidate.ids);
        break;
      }
    }
  }
  if (id.cell>=cellCount) return nullptr;
  const auto& c=reg.cells[id.cell];
  if (!c.ids || c.count>c.capacity) return nullptr;
  if (id.slot>=c.count || c.ids[id.slot]!=id.index) {
    if (std::find(c.ids,c.ids+c.count,id.index)==c.ids+c.count) return nullptr;
  }
  return r;
}

void __fastcall scan(Byte* owner,void*,void* region) {
  auto reg=std::atomic_load(&registration);
  Visit visit{reg.get(),owner,0};
  auto* previous=current;
  current=nullptr;
  if (reg && reg->live && region && owner && owner==field<Byte*>(base,0xbee15c) &&
      field<Byte*>(owner,0)==base+0xa59c7c && !field<unsigned>(owner,0x9c)) {
    DWORD thread=0;
    if (reg->thread.compare_exchange_strong(thread,GetCurrentThreadId()) || thread==GetCurrentThreadId()) {
      // Reentrant traversals share the game's list. Leave them to the game.
      if (!previous) {
        try {
          if (refresh(*reg,owner)) {
            for (auto& item:reg->instances) item.nativeVisited=false;
            current=&visit;
          }
        } catch (const std::bad_alloc&) { /* stock traversal still runs */ }
      }
    }
  }
  original(owner,region);
  current=previous;
}

// Observe the stock first visit, including visitors that its later gates reject.
// Registration order is record order. No allocation or writes to game flags.
extern "C" void __cdecl w1ObserveFarVisit(Byte* owner,Byte* record) {
  if (!current || current->owner!=owner) return;
  auto& entries=current->reg->instances;
  const auto index=field<unsigned>(record,0);
  if (entries.empty() || index<entries.front().index || index>entries.back().index) return;
  auto it=std::lower_bound(entries.begin(),entries.end(),index,
      [](const Instance& i,unsigned key){return i.index<key;});
  if (it!=entries.end() && it->index==index) it->nativeVisited=true;
}

__attribute__((naked)) void observeMark() {
  __asm__ volatile(
    "pushfl\n pushl %eax\n pushl %ecx\n pushl %edx\n pushl %esi\n pushl %edi\n"
    "call _w1ObserveFarVisit\n addl $8,%esp\n popl %edx\n popl %ecx\n popl %eax\n popfl\n"
    "jmp *_w1FarMark\n");
}

// Called at the common loop exit, BEFORE the native generation increments.
// Normal traversal has already marked both accepted and rejected visitors.
extern "C" Byte* __cdecl w1NextFar(Byte* owner,void* region) {
  if (!current || current->owner!=owner || !current->reg->live.load()) return nullptr;
  auto& reg=*current->reg;
  using Bounds=void (__thiscall*)(Byte*,Byte*,float*,float*);
  using Test=int (__fastcall*)(const float*,const float*,void*);
  auto bounds=reinterpret_cast<Bounds>(base+0x753a00);
  auto frustum=reinterpret_cast<Test>(base+0x6eff30);
  while (current->cursor<reg.instances.size()) {
    auto& item=reg.instances[current->cursor++];
    if (item.nativeVisited) continue;
    Byte* r=liveRecord(reg,owner,item,true);
    if (!r || (field<unsigned>(r,0x84)&0x08000000u)) continue;
    float lo[3]{},hi[3]{};
    bounds(owner,r,lo,hi);
    bool valid=true;
    for (int i=0;i<3;++i)
      valid &= std::isfinite(lo[i]) && std::isfinite(hi[i]) && lo[i]<=hi[i];
    if (valid && frustum(lo,hi,region)) return r;
  }
  return nullptr;
}

// A single extra iteration through the original record body, using its real
// EBP frame. After this record, both grid loops terminate at their upper
// bounds and ask for the next candidate. No cell, array header or terrain bit
// is replaced. ESI is the native record, EDI the owner, EBX its cell cursor.
__attribute__((naked)) void scanEnd() {
  __asm__ volatile(
    "pushl 8(%ebp)\n pushl %edi\n call _w1NextFar\n addl $8,%esp\n"
    "testl %eax,%eax\n jz 1f\n movl %eax,%esi\n"
    "movl 0x70(%edi),%eax\n movl %eax,-8(%ebp)\n"
    "movl 0x6c(%edi),%eax\n movl %eax,-16(%ebp)\n"
    "xorl %ebx,%ebx\n movl %ebx,-12(%ebp)\n movl $1,-20(%ebp)\n"
    "movl %edi,%ecx\n jmp *_w1FarGate\n 1: jmp *_w1FarEnd\n");
}

bool installed=false,enabled=false;
bool install() {
  if (installed) return base==reinterpret_cast<Byte*>(GetModuleHandleW(L"Game.dll"));
  base=reinterpret_cast<Byte*>(GetModuleHandleW(L"Game.dll"));
  if (!base || !IsGenuineRenderGameImage()) return false;
  const Byte prologue[]={0x55,0x8b,0xec,0x83,0xec,0x2c,0x53,0x56,0x57};
  const Byte epilogue[]={0xff,0x87,0xa4,0,0,0,0x5f,0x5e,0x5b,0x8b,0xe5,0x5d,0xc2,4,0};
  const Byte gate[]={0x89,0x86,0x84,0,0,0,0x8b,0x07,0x56,0xff,0x90,0x0c,0x01,0,0};
  if (memcmp(base+enter,prologue,sizeof(prologue)) || memcmp(base+finish,epilogue,sizeof(epilogue))
      || memcmp(base+mark,gate,sizeof(gate))) return false;
  auto status=MH_Initialize();
  if (status!=MH_OK && status!=MH_ERROR_ALREADY_INITIALIZED) return false;
  // One private cursor per entry. Supplemental visits start after the stock
  // marker store, but before its virtual object gate and all list handling.
  w1FarGate=base+mark+6;
  if (MH_CreateHook(base+enter,reinterpret_cast<void*>(scan),reinterpret_cast<void**>(&original))!=MH_OK)
    return false;
  if (MH_CreateHook(base+finish,reinterpret_cast<void*>(scanEnd),&w1FarEnd)!=MH_OK) {
    MH_RemoveHook(base+enter);
    return false;
  }
  if (MH_CreateHook(base+mark,reinterpret_cast<void*>(observeMark),&w1FarMark)!=MH_OK) {
    MH_RemoveHook(base+finish);
    MH_RemoveHook(base+enter);
    return false;
  }
  installed=true;
  return true;
}
}

bool SetFarTypes(const FarTypes& types) {
  if (!types.count) { ResetFarTypes(); return true; }
  std::lock_guard lock(setup);
  auto next=std::make_shared<Registration>();
  next->types=types;
  if (!install()) return false;
  if (!enabled) {
    if (MH_EnableHook(base+finish)!=MH_OK) return false;
    if (MH_EnableHook(base+mark)!=MH_OK) { MH_DisableHook(base+finish); return false; }
    if (MH_EnableHook(base+enter)!=MH_OK) {
      MH_DisableHook(base+mark); MH_DisableHook(base+finish); return false;
    }
    enabled=true;
  }
  auto old=std::atomic_exchange(&registration,next);
  if (old) old->live=false;
  return true;
}
void ResetFarTypes() {
  std::lock_guard lock(setup);
  auto old=std::atomic_exchange(&registration,std::shared_ptr<Registration>{});
  if (old) old->live=false;
  if (enabled) {
    MH_DisableHook(base+enter);
    MH_DisableHook(base+mark);
    MH_DisableHook(base+finish);
    enabled=false;
  }
}
}
#endif
