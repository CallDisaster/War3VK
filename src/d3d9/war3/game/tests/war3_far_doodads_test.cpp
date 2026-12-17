#include "../war3_far_doodads.cpp"
#include <cstdio>
#include <cstdlib>

// Count the actual allocation requests containing the live registration and
// vector. Allocator headers and the game process's heap reserve are separate.
namespace {
struct Allocation { uintptr_t start; size_t bytes; };
Allocation allocations[64]{};
size_t used=0;
bool recording=false;
size_t liveAllocation(const void* p) {
  const auto addr=reinterpret_cast<uintptr_t>(p);
  for (size_t i=used;i>0;--i) {
    const auto& entry=allocations[i-1];
    if (addr>=entry.start && addr-entry.start<entry.bytes) return entry.bytes;
  }
  return 0;
}
}
void* operator new(size_t bytes) {
  auto* p=std::malloc(bytes?bytes:1);
  if (!p) throw std::bad_alloc();
  if (recording && used<std::size(allocations))
    allocations[used++]={reinterpret_cast<uintptr_t>(p),bytes};
  return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p,size_t) noexcept { std::free(p); }

namespace dxvk { void Logger::info(const std::string&) {} void Logger::err(const std::string&) {}
void Logger::warn(const std::string&) {} }

// Outside the unnamed namespace: GCC gives a variable there a mangled local name
// even under extern "C", and the naked stub jumps through it by its C name.
extern "C" void* testFirstRecord;
void* testFirstRecord=nullptr;

namespace {
using namespace dxvk::war3::game;
// Supply one terrain visitor at the real first-record gate. This executes
// the original mark, object gates, append and loop exit in the mapped image.
__attribute__((naked)) void __thiscall terrainDone(Byte*,void*) {
  __asm__ volatile("push %ebp\n mov %esp,%ebp\n sub $0x2c,%esp\n push %ebx\n push %esi\n push %edi\n"
                   "mov %ecx,%edi\n mov 0x14(%edi),%esi\n andl $0xfffffeff,0x84(%esi)\n"
                   "xorl %ebx,%ebx\n mov %ebx,-4(%ebp)\n mov %ebx,-8(%ebp)\n mov %ebx,-12(%ebp)\n"
                   "mov %ebx,-16(%ebp)\n movl $1,-20(%ebp)\n jmp *_testFirstRecord\n");
}

bool check() {
  FarTypes types;
  recording=true;
  if (!ParseFarTypes("L04V,L04W,L04Y,L050",types) || types.count!=4 || !SetFarTypes(types)) return false;
  testFirstRecord=base+0x75df03;
  auto trampoline=original;
  original=reinterpret_cast<Scan>(terrainDone);
  alignas(16) Byte owner[0x120]{},records[5*0x188]{},region[0x110]{};
  unsigned members[]={0,1,2,3,4},list[8]{};
  Cell cell{5,5,members,0};
  field<Byte*>(base,0xbee15c)=owner;
  field<Byte*>(owner,0)=base+0xa59c7c;
  field<unsigned>(owner,0x10)=5;
  field<Byte*>(owner,0x14)=records;
  field<unsigned>(owner,0x3c)=8;
  field<unsigned*>(owner,0x44)=list;
  field<Cell*>(owner,0x54)=&cell;
  field<unsigned>(owner,0x5c)=field<unsigned>(owner,0x60)=1;
  for (unsigned i=0;i<5;++i) {
    Byte* r=records+0x188*i;
    field<unsigned>(r,0)=i; field<unsigned>(r,4)=i==4?0:types.codes[i];
    field<unsigned>(r,0x58)=1; // preloaded-model fast path; never dereferenced
    field<float>(r,0x60)=1;
    for (int j=0;j<3;++j) {
      field<float>(r,0x1c+4*j)=1;
      field<float>(r,0x68+4*j)=1;
      field<float>(r,0x74+4*j)=-1;
      field<float>(region,j*4)=-10;
      field<float>(region,12+j*4)=10;
    }
  }
  // Native six-plane test selects the negative corner using this descriptor.
  for(int i=0;i<6;++i) field<float>(region,0x64+16*i)=-1;
  field<unsigned>(records+2*0x188,0x84)=0x08000000u; // hidden
  field<unsigned>(records+3*0x188,0x84)=0x400u;      // slot 67, group disabled
  auto pass=[&](unsigned expected) {
    field<unsigned>(owner,0x40)=0; list[0]=UINT32_MAX; list[1]=UINT32_MAX;
    reinterpret_cast<Scan>(base+enter)(owner,region);
    return field<unsigned>(owner,0x40)==expected && (!expected || list[0]==0) && (expected!=2 || list[1]==1);
  };
  cell.count=0;
  bool ok=pass(1);
  cell.count=1;
  ok &= pass(1);  // same directory; some records have appeared, object 1 is still absent
  cell.count=5;
  ok &= pass(2);
  using TestFlag=int (__thiscall*)(Byte*,unsigned,unsigned);
  auto hasFlag=reinterpret_cast<TestFlag>(base+0x753dc0);
  ok &= hasFlag(owner,0,0x100) && !hasFlag(owner,1,0x100) && hasFlag(owner,2,0x08000000);
  field<unsigned>(records+0x188,0x84)|=0x100;
  field<unsigned>(records+2*0x188,0x84)|=0x100;
  ok &= pass(2) && hasFlag(owner,1,0x100) && hasFlag(owner,2,0x100);
  // Same table, count and rawcode after removal from its native grid.
  members[1]=4; ok &= pass(1); members[1]=1;
  field<float>(region,0x64)=1; ok &= pass(0); // positive signed plane: both outside
  field<float>(region,0x64)=-1; ok &= pass(2);
  ok &= field<unsigned>(owner,0xa4)==7;
  auto reg=std::atomic_load(&registration);
  recording=false;
  auto regBytes=liveAllocation(reg.get()), listBytes=liveAllocation(reg->instances.data());
  MEMORY_BASIC_INFORMATION a{},b{};
  ok &= regBytes>=sizeof(Registration) && listBytes==reg->instances.capacity()*sizeof(Instance);
  ok &= VirtualQuery(reinterpret_cast<void*>(trampoline),&a,sizeof(a)) &&
        VirtualQuery(w1FarEnd,&b,sizeof(b));
  std::printf("registry=%zu entry=%zu indexBytes=%zu sharedAllocation=%zu vectorAllocation=%zu "
              "trampolineRegionsBytes=%zu insertsInLastList=%u generation=%u\n",
      sizeof(Registration),sizeof(Instance),reg->instances.capacity()*sizeof(Instance),
      regBytes,listBytes,size_t(a.RegionSize+(a.BaseAddress==b.BaseAddress?0:b.RegionSize)),
      field<unsigned>(owner,0x40),field<unsigned>(owner,0xa4));
  original=trampoline;
  ResetFarTypes();
  ok &= !std::atomic_load(&registration) && base[enter]==0x55 && base[finish]==0xff && base[mark]==0x89;
  return ok;
}
}
int main(int argc,char** argv) {
  if (argc==1) {
    using namespace dxvk::war3::game;
    FarTypes ids;
    return ParseFarTypes("L04V,L050",ids) && ids.count==2 && ids.contains(0x5634304cu) &&
           !ParseFarTypes("L04V,L04V",ids) && ids.count==2 &&
           !SetFarTypes(ids) && ParseFarTypes("",ids) && SetFarTypes(ids) ? 0 : 1;
  }
  if(argc!=2) return 2;
  // Private offline image; no import resolution, DllMain or game startup.
  HMODULE image=LoadLibraryExA(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  if (!image || !dxvk::war3::game::IsGenuineRenderGameImage()) return 2;
  const bool ok=check();
  std::puts(ok?"PASS native far doodad loop":"FAIL native far doodad loop");
  return ok?0:1;
}
