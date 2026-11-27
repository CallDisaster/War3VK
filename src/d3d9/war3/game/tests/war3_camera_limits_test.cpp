// Exercise the production version witnesses and the actual VirtualProtect
// transaction. The native getter/setter below replace only the game's callbacks.
#include "../war3_camera_limits.cpp"
#include <cstdio>
#include <vector>

namespace dxvk::war3::game {
namespace {
float nearValue=100.f;
bool ignoreNear=false;
float __thiscall getNear(uintptr_t,int field) { return field==7?nearValue:-1.f; }
void __thiscall setNear(uintptr_t,int field,float value,float duration,int immediate) {
  if (field==7 && !ignoreNear && !duration && immediate==1) nearValue=value;
}

bool imageTest(const char* path) {
  // Read as data. Never execute the DLL or run its entry point.
  HANDLE file=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  if (file==INVALID_HANDLE_VALUE) return false;
  HANDLE mapping=CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr);
  CloseHandle(file);
  if (!mapping) return false;
  const auto base=reinterpret_cast<uintptr_t>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,0));
  const bool valid=base && checkedImage(base);
  if (base) UnmapViewOfFile(reinterpret_cast<void*>(base));
  CloseHandle(mapping);
  return valid;
}
}
int transaction() {
  Camera camera;
  camera.controller=1;
  std::array<std::array<float,48>,3> params{};
  for (size_t i=0;i<3;i++) {
    camera.params[i]=reinterpret_cast<uintptr_t>(params[i].data());
    params[i][33]=i==2?100.f:10000.f;
  }
  for (float nearZ:{4.f,10.f,25.f}) {
    if (!apply(camera,10000,300000,nearZ,getNear,setNear) || nearValue!=nearZ ||
        params[0][33]!=300000 || params[1][33]!=300000) return 1;
    if (!apply(camera,300000,10000,100,getNear,setNear) || nearValue!=100) return 2;
  }
  params[1][33]=9999;
  if (apply(camera,10000,300000,4,getNear,setNear) || params[0][33]!=10000 ||
      params[1][33]!=9999 || nearValue!=100) return 3;
  params[1][33]=10000;
  ignoreNear=true;
  if (apply(camera,10000,300000,4,getNear,setNear) || params[0][33]!=10000 || params[1][33]!=10000) return 4;
  return 0;
}
}
int main(int argc,char** argv) {
  using namespace dxvk::war3::game;
  if (argc==2 && !imageTest(argv[1])) return 5;
  if (checkedImage(0)) return 6;
  int result=transaction();
  std::printf("camera limits: transaction=%d genuine image=%s\n",result,argc==2?"checked":"not requested");
  return result;
}
