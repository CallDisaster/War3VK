#include "war3_camera_limits.h"
#include "../core/war3_memory.h"
#include "../../d3d9_war3_debug.h"

#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace dxvk::war3::game {
namespace {
// The v1.27a native SetCameraField resolves the active UI camera and dispatches
// by field. Its constructor copies the template bounds into each parameter.
// Leave the templates alone so a future camera starts with the game defaults.
struct Camera {
  uintptr_t controller = 0;
  std::array<uintptr_t, 3> params{};
  std::array<uint32_t, 3> serials{};
  bool operator==(const Camera& other) const {
    return controller==other.controller && params==other.params && serials==other.serials;
  }
};
struct Override {
  Camera owner;
  float maximum = 10000.f;
  float originalNear = 0, originalDistance = 0, originalFar = 0;
};
Override active;
struct EditorLimits { bool owned = false; float previousMax{}, previousNear{}; };
EditorLimits editor;

template<class T>
bool read(uintptr_t address, T& value) {
  return address && SafeCopy(&value, reinterpret_cast<const void*>(address), sizeof(value));
}

bool checkedImage(uintptr_t base) {
  IMAGE_DOS_HEADER dos{};
  IMAGE_NT_HEADERS32 pe{};
  if (!read(base,dos) || dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<=0 ||
      dos.e_lfanew>0x1000 || !read(base+dos.e_lfanew,pe) || pe.Signature!=IMAGE_NT_SIGNATURE ||
      pe.FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 || pe.FileHeader.TimeDateStamp!=0x56bd0e1c ||
      pe.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC || pe.OptionalHeader.SizeOfImage<=0xbe6354)
    return false;
  for (unsigned rva : {0xa538b4u,0xa538bcu,0xa538f4u}) {
    float value;
    if (!read(base+rva,value) || value!=10000.f) return false;
  }
  const uint8_t nativeUI[]={0x33,0xd2,0x8d,0x4a,0x01,0xe8,0x23,0xb2,0x15,0x00};
  const uint8_t getter[]={0x55,0x8b,0xec,0x8b,0x45,0x08,0x83,0xec,0x24,0x83,0xf8,0x09};
  const uint8_t setter[]={0x55,0x8b,0xec,0xf3,0x0f,0x10,0x45,0x10,0x0f,0x57,0xd2};
  const uint8_t uiCamera[]={0x8b,0x81,0x54,0x02,0x00,0x00,0xc3};
  const uint8_t paramRef[]={0x8b,0x51,0x0c,0x83,0xec,0x14,0x8b,0x49,0x08,0x56,0xe8,0x8e,0xc3,0xff,0xff};
  const uint8_t clampMax[]={0x0f,0x2f,0x49,0x04};
  return SafeEqualUntrustedToTrusted(reinterpret_cast<void*>(base+0x1f4173),nativeUI,sizeof(nativeUI))
      && SafeEqualUntrustedToTrusted(reinterpret_cast<void*>(base+0x34da20),uiCamera,sizeof(uiCamera))
      && SafeEqualUntrustedToTrusted(reinterpret_cast<void*>(base+0x3afb3),paramRef,sizeof(paramRef))
      && SafeEqualUntrustedToTrusted(reinterpret_cast<void*>(base+0x3b000),clampMax,sizeof(clampMax))
      && SafeEqualUntrustedToTrusted(reinterpret_cast<void*>(base+0x343000),getter,sizeof(getter))
      && SafeEqualUntrustedToTrusted(reinterpret_cast<void*>(base+0x345760),setter,sizeof(setter));
}

bool resolve(uintptr_t base, Camera& camera, bool initialize = false) {
  uintptr_t ui=0, pool=0, vtable=0;
  if (!read(base+0xbe6350,ui)) return false;
  if (!ui && initialize) {
    // Match SetCameraField at 1F4170 during map main, including its lazy UI init.
    using GameUI = uintptr_t (__fastcall*)(int,int);
    ui=reinterpret_cast<GameUI>(base+0x34f3a0)(1,0);
  }
  if (!ui || !read(ui+0x254,camera.controller) || !camera.controller ||
      !read(camera.controller,vtable) || vtable!=base+0x98b37c ||
      !read(base+0xbe40a8,pool) || !pool) return false;
  // Read through the same indexed, serial-checked reference as Game.dll+37350.
  constexpr unsigned fields[]={0xfc,0x114,0x12c}; // distance, far, near
  for (size_t i=0;i<camera.params.size();++i) {
    uintptr_t wrapper=camera.controller+fields[i], slots=0;
    uint32_t key=0, count=0, marker=0, serial=0;
    if (!read(wrapper+8,key) || !read(wrapper+12,camera.serials[i])) return false;
    const uintptr_t bank=pool+((key>>31)?0x20:0);
    key &= 0x7fffffff;
    if (!read(bank+0x1c,count) || key>=count || !read(bank+0xc,slots) || !slots ||
        key>(std::numeric_limits<uintptr_t>::max()-slots-4)/8) return false;
    const uintptr_t slot=slots+8*key;
    if (!read(slot,marker) || marker!=0xfffffffe || !read(slot+4,camera.params[i]) ||
        !camera.params[i] || !read(camera.params[i]+0x18,serial) || serial!=camera.serials[i])
      return false;
  }
  return true;
}

bool setBound(uintptr_t param,float expected,float value) {
  float original;
  auto* ptr=reinterpret_cast<float*>(param+0x84);
  MEMORY_BASIC_INFORMATION page{};
  if (!read(param+0x84,original) || original!=expected ||
      !VirtualQuery(ptr,&page,sizeof(page)) || page.State!=MEM_COMMIT || page.Protect!=PAGE_READWRITE)
    return false;
  DWORD old=0, ignored=0;
  if (!VirtualProtect(ptr,sizeof(*ptr),PAGE_READWRITE,&old)) return false;
  *ptr=value;
  if (VirtualProtect(ptr,sizeof(*ptr),old,&ignored)) return true;
  // The checked heap page was already PAGE_READWRITE. Undo the store as well.
  *ptr=original;
  VirtualProtect(ptr,sizeof(*ptr),old,&ignored);
  return false;
}

using GetField=float (__thiscall*)(uintptr_t,int);
using SetField=void (__thiscall*)(uintptr_t,int,float,float,int);

bool apply(const Camera& camera,float expected,float maximum,float nearZ,GetField get,SetField set) {
  const float priorNear=get(camera.controller,7);
  if (!std::isfinite(priorNear) || !setBound(camera.params[0],expected,maximum)) return false;
  if (!setBound(camera.params[1],expected,maximum)) {
    setBound(camera.params[0],maximum,expected);
    return false;
  }
  set(camera.controller,7,nearZ,0.f,1);
  if (get(camera.controller,7)==nearZ) return true;
  set(camera.controller,7,priorNear,0.f,1);
  setBound(camera.params[1],maximum,expected);
  setBound(camera.params[0],maximum,expected);
  return false;
}
}

static bool setLimits(float maximum,float nearZ) noexcept {
  if (!(maximum>=10000.f && maximum<=400000.f && nearZ>=1.f && nearZ<=100.f)) return false;
  const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"Game.dll"));
  Camera camera;
  if (!checkedImage(base) || !resolve(base,camera,true)) return false;
  if (active.owner.controller && !(camera==active.owner)) return false;
  const float expected=active.owner.controller?active.maximum:10000.f;
  for (size_t i=0;i<3;++i) {
    std::array<float,2> bounds{};
    if (!read(camera.params[i]+0x80,bounds) ||
        bounds[0]!=(i==2?0.f:100.f) || bounds[1]!=(i==2?100.f:expected)) return false;
  }
  const auto get=reinterpret_cast<GetField>(base+0x343000);
  const float firstNear=active.owner.controller?active.originalNear:get(camera.controller,7);
  const float firstDist=active.owner.controller?active.originalDistance:get(camera.controller,0);
  const float firstFar=active.owner.controller?active.originalFar:get(camera.controller,1);
  const auto set=reinterpret_cast<SetField>(base+0x345760);
  if (!std::isfinite(firstDist) || !std::isfinite(firstFar) || !apply(camera,expected,maximum,nearZ,get,set)) return false;
  // Tightening a ceiling does not retroactively change an existing camera field.
  if (maximum < expected) {
    for (int field : {0, 1}) {
      if (get(camera.controller,field) > maximum) set(camera.controller,field,maximum,0.f,1);
    }
  }
  active={camera,maximum,firstNear,firstDist,firstFar};
  war3dbg::Print("WarVK camera.setLimits: maximum=%.1f near=%.2f\n",maximum,nearZ);
  return true;
}

bool SetCameraLimits(float maximum,float nearZ) noexcept {
  if (!setLimits(maximum,nearZ)) {
    war3dbg::Print("WarVK camera.setLimits: refused image, current controller, bounds or native readback\n");
    return false;
  }
  // A later map-script command supersedes a transient editor override.
  editor={};
  return true;
}

bool SetEditorCameraLimits(float maximum,float nearZ) noexcept {
  const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"Game.dll"));
  Camera camera;
  if (!checkedImage(base) || !resolve(base,camera)) return false;
  const float previousNear=reinterpret_cast<GetField>(base+0x343000)(camera.controller,7);
  const float previousMax=active.owner.controller?active.maximum:10000.f;
  if (maximum<previousMax) maximum=previousMax;
  if (!nearZ) nearZ=previousNear;
  if (maximum==previousMax && nearZ==previousNear) return true;
  if (!setLimits(maximum,nearZ)) return false;
  if (!editor.owned) editor={true,previousMax,previousNear};
  return true;
}

void RestoreEditorCameraLimits() noexcept {
  if (editor.owned && setLimits(editor.previousMax,editor.previousNear)) editor={};
}

void RestoreCameraLimits() noexcept {
  editor={};
  if (!active.owner.controller) return;
  const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"Game.dll"));
  Camera current;
  if (checkedImage(base) && resolve(base,current) && current==active.owner) {
    const auto get=reinterpret_cast<GetField>(base+0x343000);
    const auto set=reinterpret_cast<SetField>(base+0x345760);
    if (!apply(current,active.maximum,10000.f,active.originalNear,get,set)) {
      war3dbg::Print("WarVK camera.setLimits: could not restore active camera\n");
      return;
    }
    set(current.controller,0,active.originalDistance,0.f,1);
    set(current.controller,1,active.originalFar,0.f,1);
  }
  active={};
}
}
