#include "war3_geoset_rings.h"
#include <windows.h>
#ifndef _WIN64
#include <wincrypt.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <mutex>
#include "../../../util/log/log.h"

namespace dxvk::war3::game {
namespace {
constexpr uint32_t stride[] = {24, 28, 32, 36, 40, 44};
constexpr uint32_t capacity(uint32_t bytes) {
  return (std::min)(32768u, 1048576u / bytes);
}
constexpr uint32_t vertices[] = {capacity(24), capacity(28), capacity(32),
                                 capacity(36), capacity(40), capacity(44)};
constexpr uint32_t indices = 98304;
constexpr uint32_t pageRva = 0xee000;
constexpr size_t pageBytes = 4096;
constexpr size_t upload = 0xb4d, reserve = 0xd45;

// Two callers of the same allocator, both on this page. The third caller
// allocates a named mesh's own buffers and must retain its exact sizes.
constexpr std::array<uint8_t,20> originalUpload{
  0x68,0x00,0xc0,0,0, 0x8d,0x83,0xc0,0x06,0,0, 0x8d,0x04,0x88,
  0x50,0x68,0x00,0x40,0,0};
constexpr std::array<uint8_t,29> originalReserve{
  0x68,0x00,0xc0,0,0, 0x8d,0x87,0xc0,0x06,0,0, 0x89,0xb7,0x14,0x07,0,0,
  0x8b,0x75,0x10, 0x8d,0x04,0x88,0x50,0x68,0x00,0x40,0,0};

template<size_t N> auto newArguments(std::array<uint8_t,N> bytes) {
  static_assert(sizeof(uintptr_t)==4);
  // Fuse the two native LEAs into lea eax,[device + ecx*4 + 6c0h].
  // The two bytes saved let the final PUSH select a count by format. Both
  // call sites retain their register, stack, flag and return-address ABI.
  std::memcpy(bytes.data()+1,&indices,4);
  bytes[6]=0x84;
  bytes[7]=(N==originalUpload.size() ? 0x8b : 0x8f); // EBX or EDI, index ECX
  constexpr uint32_t slots=0x6c0;
  std::memcpy(bytes.data()+8,&slots,4);
  if constexpr (N==originalReserve.size())
    std::copy_n(originalReserve.data()+11,9,bytes.data()+12); // save/load ESI
  auto* end=bytes.data()+N;
  end[-8]=0x50; // push eax
  end[-7]=0xff; end[-6]=0x34; end[-5]=0x8d; // push [ecx*4 + vertices]
  const auto table=reinterpret_cast<uintptr_t>(vertices);
  std::memcpy(end-4,&table,4);
  return bytes;
}

bool genuineFile(const wchar_t* path) {
  static constexpr std::array<BYTE,32> expected{
    0xe0,0x4d,0x17,0x16,0x60,0x3c,0x07,0x5e,0xb0,0xc8,0xe1,0xe2,0x1c,0xf1,0x09,0x3a,
    0x66,0x4a,0xdc,0x52,0x49,0xef,0xab,0x39,0x6b,0xfa,0x08,0xd7,0xb0,0x9d,0x0c,0x3a};
  HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                          FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
  if (file==INVALID_HANDLE_VALUE) return false;
  HCRYPTPROV provider=0;
  HCRYPTHASH hash=0;
  bool ok=CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)
       && CryptCreateHash(provider,CALG_SHA_256,0,0,&hash);
  BYTE chunk[32768];
  while (ok) {
    DWORD n=0;
    ok=ReadFile(file,chunk,sizeof(chunk),&n,nullptr);
    if (!ok || !n) break;
    ok=CryptHashData(hash,chunk,n,0);
  }
  std::array<BYTE,32> actual{};
  DWORD n=actual.size();
  ok=ok && CryptGetHashParam(hash,HP_HASHVAL,actual.data(),&n,0) && actual==expected;
  if (hash) CryptDestroyHash(hash);
  if (provider) CryptReleaseContext(provider,0);
  CloseHandle(file);
  return ok;
}

bool imageLayout(const uint8_t* base) {
  if (!base) return false;
  auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  if (dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<=0 || dos->e_lfanew>0x1000) return false;
  auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
  return nt->Signature==IMAGE_NT_SIGNATURE && nt->FileHeader.Machine==IMAGE_FILE_MACHINE_I386
    && nt->FileHeader.TimeDateStamp==0x56bd0e1c && nt->OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR32_MAGIC
    && nt->OptionalHeader.SizeOfImage==0xcd8000 && !std::memcmp(base+0xb665cc,stride,sizeof(stride));
}

bool changeArguments(uint8_t* page,bool enable) {
  const auto wideUpload=newArguments(originalUpload);
  const auto wideReserve=newArguments(originalReserve);
  const auto& oldA=enable?originalUpload:wideUpload;
  const auto& oldB=enable?originalReserve:wideReserve;
  const auto& newA=enable?wideUpload:originalUpload;
  const auto& newB=enable?wideReserve:originalReserve;
  if (std::memcmp(page+upload,oldA.data(),oldA.size())
   || std::memcmp(page+reserve,oldB.data(),oldB.size())) return false;
  DWORD previous, ignored;
  if (!VirtualProtect(page,pageBytes,PAGE_EXECUTE_READWRITE,&previous)) return false;
  auto write=[&](const auto& a,const auto& b) {
    std::memcpy(page+upload,a.data(),a.size());
    std::memcpy(page+reserve,b.data(),b.size());
    return FlushInstructionCache(GetCurrentProcess(),page,pageBytes);
  };
  if (write(newA,newB) && VirtualProtect(page,pageBytes,previous,&ignored)) return true;
  write(oldA,oldB);
  VirtualProtect(page,pageBytes,previous,&ignored);
  return false;
}

uint8_t* ownedPage=nullptr;
unsigned devices=0;
std::mutex lifetime;
// On by default since 2026-11-27: geosets over 16384 vertices or 49152 indices
// draw instead of vanishing (and no longer tear models into checkerboards).
// Content within the native limits keeps the native ring bases. Only the
// verified 1.27a Game.dll is changed. WARVK_LARGE_GEOSETS=0 restores the
// native rings for diagnosis.
bool requested() {
  static const bool on=[] {
    wchar_t value[2]{};
    return !(GetEnvironmentVariableW(L"WARVK_LARGE_GEOSETS",value,2)==1 && value[0]==L'0');
  }();
  return on;
}
} // namespace

bool IsGenuineRenderGameImage() {
  auto module=GetModuleHandleW(L"Game.dll");
  wchar_t path[MAX_PATH]{};
  auto n=module?GetModuleFileNameW(module,path,MAX_PATH):0;
  return n && n < MAX_PATH && imageLayout(reinterpret_cast<const uint8_t*>(module)) && genuineFile(path);
}

void AcquireGeosetRings() {
  if (!requested()) return;
  std::lock_guard lock(lifetime);
  if (devices++) return;
  if (ownedPage) return; // retained after a failed restore; never overwrite another edit
  auto module=GetModuleHandleW(L"Game.dll");
  wchar_t path[MAX_PATH]{};
  const auto size=module?GetModuleFileNameW(module,path,MAX_PATH):0;
  auto* base=reinterpret_cast<uint8_t*>(module);
  if (!size || size>=MAX_PATH || !genuineFile(path) || !imageLayout(base)
   || !changeArguments(base+pageRva,true)) {
    Logger::warn("WarVK large geosets: refused native ring allocation change");
    return;
  }
  ownedPage=base+pageRva;
  Logger::info("WarVK large geosets: enabled, 32768 vertices at stride 32, 98304 indices");
}

void ReleaseGeosetRings() {
  if (!requested()) return;
  std::lock_guard lock(lifetime);
  if (!devices || --devices || !ownedPage) return;
  if (changeArguments(ownedPage,false)) {
    ownedPage=nullptr;
    Logger::info("WarVK large geosets: restored native ring allocation");
  } else {
    Logger::err("WarVK large geosets: native ring restore failed");
  }
}
} // namespace dxvk::war3::game
#else
namespace dxvk::war3::game {
void AcquireGeosetRings() {}
void ReleaseGeosetRings() {}
}
#endif
