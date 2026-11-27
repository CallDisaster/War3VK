#include "../war3_geoset_rings.cpp"
#include <cstdio>

namespace dxvk {
void Logger::info(const std::string&) {}
void Logger::warn(const std::string&) {}
void Logger::err(const std::string&) {}
}
namespace {
using namespace dxvk::war3::game;

bool protection(void* page,DWORD expected) {
  MEMORY_BASIC_INFORMATION info{};
  return VirtualQuery(page,&info,sizeof(info)) && info.Protect==expected;
}

uint32_t word(const uint8_t* p) {
  uint32_t result;
  std::memcpy(&result,p,4);
  return result;
}

// Check the two argument producers independently of newArguments, including
// the saved register in the combined VB/IB reservation. No game code executes.
bool arguments(const uint8_t* p,bool combined) {
  const uint8_t* push=p+(combined?22:13);
  if (p[0]!=0x68 || word(p+1)!=98304 || p[5]!=0x8d || p[6]!=0x84
   || p[7]!=(combined?0x8f:0x8b) || word(p+8)!=0x6c0) return false;
  constexpr uint8_t preserve[]={0x89,0xb7,0x14,0x07,0,0,0x8b,0x75,0x10};
  constexpr uint8_t pushIndexed[]={0x50,0xff,0x34,0x8d};
  if (combined && std::memcmp(p+12,preserve,sizeof(preserve))) return false;
  if (std::memcmp(push-1,pushIndexed,sizeof(pushIndexed)) || word(push+3)!=uintptr_t(vertices)) return false;
  constexpr unsigned want[]={32768,32768,32768,29127,26214,23831};
  for (unsigned i=0;i<6;++i) {
    if (vertices[i]!=want[i] || vertices[i]*stride[i]>1048576) return false;
    // Native old cursor threshold is deliberately preserved: a large lock
    // and the following append start at zero. Small appends use normal bases.
    unsigned cursor=0;
    for (unsigned n:{120u,320u,16384u,vertices[i],1u,16383u}) {
      unsigned base=(cursor+n<=16384)?cursor:0;
      if (base+n>vertices[i]) return false;
      cursor=base+n;
    }
  }
  return true;
}

bool transaction(uint8_t* page) {
  std::array<uint8_t,pageBytes> initial{};
  std::memcpy(initial.data(),page,pageBytes);
  DWORD ignored;
  if (!VirtualProtect(page,pageBytes,PAGE_READONLY,&ignored) || !changeArguments(page,true)
   || !protection(page,PAGE_READONLY) || !arguments(page+upload,false) || !arguments(page+reserve,true)
   || changeArguments(page,true) || !changeArguments(page,false) || !protection(page,PAGE_READONLY)
   || std::memcmp(page,initial.data(),pageBytes)) return false;
  if (!VirtualProtect(page,pageBytes,PAGE_READWRITE,&ignored)) return false;
  page[reserve+1]^=1;
  initial[reserve+1]^=1;
  return !changeArguments(page,true) && !std::memcmp(page,initial.data(),pageBytes);
}

bool run(const wchar_t* path) {
  auto* page=static_cast<uint8_t*>(VirtualAlloc(nullptr,pageBytes,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
  if (!page) return false;
  bool ok=true;
  if (path) {
    HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if (f==INVALID_HANDLE_VALUE) { VirtualFree(page,0,MEM_RELEASE); return false; }
    HANDLE map=CreateFileMappingW(f,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr);
    auto* base=map?static_cast<const uint8_t*>(MapViewOfFile(map,FILE_MAP_READ,0,0,0)):nullptr;
    ok=genuineFile(path) && imageLayout(base);
    if (ok) std::memcpy(page,base+pageRva,pageBytes);
    if (base) UnmapViewOfFile(base);
    if (map) CloseHandle(map);
    CloseHandle(f);
  } else {
    std::memcpy(page+upload,originalUpload.data(),originalUpload.size());
    std::memcpy(page+reserve,originalReserve.data(),originalReserve.size());
  }
  ok=ok && transaction(page);
  VirtualFree(page,0,MEM_RELEASE);
  return ok;
}
}
int main(int argc,char** argv) {
  wchar_t path[MAX_PATH]{};
  if (argc>2 || (argc==2 && !MultiByteToWideChar(CP_ACP,0,argv[1],-1,path,MAX_PATH))) return 2;
  bool ok=run(argc==2?path:nullptr);
  std::printf("geoset rings: %s, genuine image %s\n",ok?"PASS":"FAIL",argc==2?"requested":"not requested");
  return ok?0:1;
}
