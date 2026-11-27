#pragma once

// Private sandbox film protocol. No D3D transport records are involved.
#include <windows.h>
#include <cstdint>
#include <array>
#include <string>
#include <stdexcept>
#include <limits>

namespace warvk::film_actor {

struct Sample {
  uint32_t frame, timeMs, sequence, phaseMs;
};
inline Sample sample(uint32_t frame) {
  const uint64_t ms=uint64_t(frame)*1000/24;
  if(ms>UINT32_MAX || frame<10020)throw std::out_of_range("film actor frame outside ending");
  const auto time=uint32_t(ms);
  if(frame<10092)return {frame,time,0,(time-417500)%1500};
  if(frame<10356)return {frame,time,22,time-420500};
  return {frame,time,23,(time-431500)%4000};
}

struct Actor {
  uint32_t handle, epoch, appliedSample, appliedFrame, observedFrame, sequence, phaseMs;
  float world[3], mapWorld[3];
  uint32_t clipStart, clipEnd, evaluatedStamp;
  uint32_t matrixValid;
  float uniformScale, spriteMatrix[12];
};
struct Packet {
  uint32_t version, request, committed, stopped;
  Sample target;
  Actor actor;
};
static_assert(sizeof(Packet)==152 && sizeof(Actor)==120,"x86/x64 film packet");
// The front may queue more Presents while the host writes a PNG. Keep exact
// owner-thread observations: a range between two polls is not frame evidence.
struct Mailbox : Packet {
  std::array<Actor,64> history;
  void record() { history[actor.observedFrame % history.size()]=actor; }
  Packet atFrame(uint32_t frame) const {
    Packet selected=static_cast<const Packet&>(*this);
    const auto& old=history[frame % history.size()];
    if(old.observedFrame==frame && old.handle==actor.handle && old.epoch==actor.epoch &&
       old.appliedSample==request)selected.actor=old;
    return selected;
  }
};
static_assert(sizeof(Mailbox)==7832,"private film history ABI");
inline bool matches(const Packet& p,uint32_t camera,uint32_t fresh,uint32_t previous,uint32_t epoch) {
  const auto& a=p.actor;
  const uint32_t begins=p.target.sequence==0?1500:p.target.sequence==22?340000:352000;
  const uint32_t ends=p.target.sequence==0?3000:p.target.sequence==22?351000:356000;
  return p.version==3 && !p.stopped && a.clipStart==begins && a.clipEnd==ends &&
         a.evaluatedStamp==begins+p.target.phaseMs && p.request && p.request==p.committed+1 && a.handle && a.epoch &&
         (!epoch || epoch==a.epoch) && a.appliedSample==p.request && a.sequence==p.target.sequence &&
         a.phaseMs==p.target.phaseMs && a.observedFrame==camera && camera==fresh &&
         camera>previous && camera>a.appliedFrame;
}

class Channel {
  HANDLE mapping=nullptr, mutex=nullptr;
  Mailbox* data=nullptr;
public:
  Channel()=default;
  Channel(const Channel&)=delete;
  ~Channel(){if(data)UnmapViewOfFile(data);if(mapping)CloseHandle(mapping);if(mutex)CloseHandle(mutex);}
  static std::wstring token() {
    wchar_t v[40]{};
    const auto n=GetEnvironmentVariableW(L"WARVK_FILM_ACTOR_SESSION",v,40);
    if(!n)return {};
    if(n!=32 || std::wstring(v).find_first_not_of(L"0123456789abcdef")!=std::wstring::npos)
      throw std::runtime_error("invalid film actor session");
    return v;
  }
  // Only the host creates the mapping. A map may try again until the host opens.
  bool open(const std::wstring& token,bool create) {
    if(data)return true;
    auto name=L"Local\\WarVK-FilmActor-r3-"+token;
    HANDLE lock=create?CreateMutexW(nullptr,FALSE,(name+L"-lock").c_str()):
      OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,(name+L"-lock").c_str());
    if(!lock)return false;
    auto handle=create?CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Mailbox),name.c_str()):
      OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name.c_str());
    if(!handle || (create && GetLastError()==ERROR_ALREADY_EXISTS)){
      if(handle)CloseHandle(handle);CloseHandle(lock);return false;
    }
    auto view=static_cast<Mailbox*>(MapViewOfFile(handle,FILE_MAP_ALL_ACCESS,0,0,sizeof(Mailbox)));
    if(!view){CloseHandle(handle);CloseHandle(lock);return false;}
    data=view;mapping=handle;mutex=lock;
    return true;
  }
  template<class F> void edit(F function) {
    const auto status=WaitForSingleObject(mutex,250);
    if(status==WAIT_ABANDONED){ReleaseMutex(mutex);throw std::runtime_error("film actor peer abandoned sample");}
    if(status!=WAIT_OBJECT_0)throw std::runtime_error("film actor channel timeout");
    struct Unlock { HANDLE handle; ~Unlock(){ReleaseMutex(handle);} } unlock{mutex};
    function(*data);
  }
};
} // namespace warvk::film_actor
