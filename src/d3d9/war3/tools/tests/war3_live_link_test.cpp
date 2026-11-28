// The pipe, reducer, object table and mailbox ownership are production code.
// Only the callbacks that require a running JASS VM or a D3D device are fakes.
#include "../war3_live_link.h"
#include "../war3_capture_destination.h"
#include "../../hooks/war3_jass_command_bridge.h"
#include "../../game/war3_camera_limits.h"
#include "../../japi/war3_japi_v1.h"
#include "../../war3.h"
#include "../../../d3d9_war3_settings.h"
#include <cstdio>
#include <sstream>
#include <set>

namespace {
dxvk::War3RenderSettings settings;
dxvk::war3::hooks::JassCameraSnapshotTestResult actual;
std::set<int> lights;
unsigned applications=0, radii=0, colorChanges=0, creations=0;
DWORD gameThread;
bool wrongThread=false;
void threadCheck() { if (GetCurrentThreadId()!=gameThread) wrongThread=true; }
}
namespace dxvk::war3 {
struct War3SettingsWrite::Impl {};
War3SettingsWrite::War3SettingsWrite() noexcept=default;
War3SettingsWrite::~War3SettingsWrite()=default;
War3SettingsWrite::operator bool() const noexcept { return true; }
War3RenderSettings* War3SettingsWrite::operator->() const noexcept { return &settings; }
War3RenderSettings& War3SettingsWrite::operator*() const noexcept { return settings; }
War3SettingsWrite GetMutableSettings() { threadCheck(); return {}; }
bool GetSettingsSnapshot(War3RenderSettings& out) { threadCheck(); out=settings; return true; }
namespace japi {
bool CommandCarrier(std::string_view n,Carrier& carrier) noexcept {
  carrier=n=="pointLight.create"?Carrier::Hotkey:Carrier::Preloader;
  return true;
}
Reply Dispatch(Carrier c,std::string_view line) noexcept {
  threadCheck();
  Reply r;
  r.consumed=true;
  std::istringstream in{std::string(line)};
  std::string prefix,n,arg;
  std::getline(in,prefix,';'); std::getline(in,n,';'); std::getline(in,arg,';');
  if (n=="pointLight.create" && c==Carrier::Hotkey) { r.integer=100+int(++creations); lights.insert(r.integer); }
  else if (n=="pointLight.destroy") lights.erase(std::stoi(arg.substr(2)));
  else if (n=="pointLight.setRadius" && lights.count(std::stoi(arg.substr(2)))) ++radii;
  else if (n=="pointLight.setColorIntensity" && lights.count(std::stoi(arg.substr(2)))) ++colorChanges;
  else if (n=="sun.setEnabled") settings.sun.enabled=arg=="b:1";
  else r.error=ErrorCode::BackendRejected;
  return r;
}
const char* GetErrorText(ErrorCode) noexcept { return "backend rejected"; }
}
namespace game {
bool SetEditorCameraLimits(float,float nearZ) noexcept { threadCheck(); actual.nearZ=nearZ; return true; }
void RestoreEditorCameraLimits() noexcept { threadCheck(); }
}
namespace hooks {
JassCameraSnapshotTestResult SnapshotJassCamera(bool) { threadCheck(); actual.invoked=true; return actual; }
JassCameraApplyTestResult ApplyJassCamera(float x,float y,float dist,float angle,float rot,float fov,
    float farZ,float roll,float z,float,bool) {
  threadCheck(); ++applications;
  actual.targetX=x; actual.targetY=y; actual.farZ=farZ; actual.roll=roll; actual.zOffset=z;
  actual.targetDistance=dist; actual.angleOfAttack=angle; actual.rotation=rot; actual.fieldOfView=fov;
  JassCameraApplyTestResult r; r.invoked=true; return r;
}
bool GetJassCameraBounds(float& minX,float& minY,float& maxX,float& maxY,std::string&) {
  threadCheck(); minX=minY=-1.0e6f; maxX=maxY=1.0e6f; return true;
}
}
}
int main(int argc,char** argv) {
  using namespace dxvk::war3::tools;
  if (argc==2 && std::string(argv[1])=="--off") {
    _putenv_s("WARVK_LIVELINK","0");
    livelink::start();
    return livelink::enabled() ? 1 : 0;
  }
  if (argc==2 && std::string(argv[1])=="--destinations") {
    LocalPipeAccess access;
    BOOL present=FALSE, defaulted=TRUE;
    PACL acl=nullptr;
    if (!access.get() || !GetSecurityDescriptorDacl(access.get()->lpSecurityDescriptor,
        &present,&acl,&defaulted) || !present || !acl || acl->AceCount!=2) return 3;
    HANDLE token=nullptr;
    if (!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)) return 3;
    WinHandle tokenOwner(token);
    DWORD size=0;
    GetTokenInformation(token,TokenUser,nullptr,0,&size);
    std::vector<BYTE> user(size);
    if (!GetTokenInformation(token,TokenUser,user.data(),size,&size)) return 3;
    bool system=false, own=false;
    for (DWORD i=0;i<acl->AceCount;++i) {
      void* raw=nullptr;
      if (!GetAce(acl,i,&raw)) return 3;
      auto* ace=static_cast<ACCESS_ALLOWED_ACE*>(raw);
      if (ace->Header.AceType!=ACCESS_ALLOWED_ACE_TYPE) return 3;
      own |= EqualSid(&ace->SidStart,reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid)!=0;
      system |= IsWellKnownSid(&ace->SidStart,WinLocalSystemSid)!=0;
    }
    if (!own || !system) return 3;
    const auto root=GameFolder()/"WarVK"/"Temp";
    const auto file=root/("w1-"+std::to_string(GetCurrentProcessId())+".bmp");
    bool good=false;
    { CaptureDestination under; good=under.pin(root,file); }
    if (good) {
      const auto alias=file.parent_path()/(file.stem().wstring()+L"-alias.bmp");
      if (!CreateHardLinkW(alias.c_str(),file.c_str(),nullptr)) return 4;
      CaptureDestination linked;
      good=!linked.pin(root,alias);
      std::filesystem::remove(alias);
      std::filesystem::remove(file);
    }
    CaptureDestination outside,relative,stream;
    return good && !outside.pin(root,root.parent_path()/"outside.bmp") &&
        !relative.pin(root,"../outside.bmp") && !stream.pin(root,"test:stream.bmp") ? 0:2;
  }
  if (argc!=2 || std::string(argv[1])!="--serve") return 1;
  gameThread=GetCurrentThreadId();
  settings.sun.enabled=true;
  livelink::start();
  if (!livelink::enabled()) return 2;
  const ULONGLONG deadline=GetTickCount64()+30000;
  bool advanced=false;
  for (;;) {
    const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    livelink::publish(identity,identity,0,0,1902,963,1902,963);
    livelink::pump();
    if (!advanced && creations==2) { livelink::mapReset(); advanced=true; }
    if (advanced && creations==3 && lights.empty()) break;
    if (GetTickCount64()>deadline) { livelink::stop(); return 3; }
    Sleep(16);
  }
  // Allow delivery of the final acknowledgement on the worker.
  Sleep(100);
  livelink::stop();
  std::printf("camera applications=%u radius calls=%u maps=2 restored=%d wrongThread=%d\n",
      applications,radii,settings.sun.enabled,wrongThread);
  return !wrongThread && settings.sun.enabled && radii==1 && colorChanges==1 && applications>0 && applications<=600 ? 0:4;
}
