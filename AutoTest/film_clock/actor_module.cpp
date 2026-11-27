// Map-owned module for the 1.27a sandbox. Only JASS callbacks on the map
// thread touch the registered unit. No scheduler or render hook is installed.
#include "../../src/d3d9/war3/japi/warvk_module_abi.h"
#include "../../src/d3d9/jass/war3_game_struct.h"
#include "../../tools/render_host/dxvk_core/nextgen/film_actor_clock.h"
#include <bcrypt.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <memory>

namespace {
using namespace warvk::film_actor;
static_assert(sizeof(void*)==4 && offsetof(CWidget,sprite)==0x28);
static_assert(offsetof(CSpriteUber,anim_time_override_sec)==0xa0 && offsetof(CSpriteUber,x)==0xc0);
const WarVKModuleHostV1* service;
std::unique_ptr<Channel> channel;
uintptr_t base;
uint32_t actorHandle,epoch,threadId;
CSpriteUber* initialSprite;
float previousTime;
uint32_t previousOverride;

bool knownGame(HMODULE game){
  wchar_t path[32768];
  if(!GetModuleFileNameW(game,path,32768))return false;
  FILE* file=_wfopen(path,L"rb");
  if(!file)return false;
  BCRYPT_ALG_HANDLE algo=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
  std::array<unsigned char,32> digest{};
  bool ok=BCryptOpenAlgorithmProvider(&algo,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0 &&
          BCryptCreateHash(algo,&hash,nullptr,0,nullptr,0,0)>=0;
  std::array<unsigned char,32768> buf{};
  while(ok){
    size_t got=fread(buf.data(),1,buf.size(),file);
    if(got)ok=BCryptHashData(hash,buf.data(),ULONG(got),0)>=0;
    if(got<buf.size()){ok=ok && !ferror(file);break;}
  }
  if(ok)ok=BCryptFinishHash(hash,digest.data(),digest.size(),0)>=0;
  if(hash)BCryptDestroyHash(hash);
  if(algo)BCryptCloseAlgorithmProvider(algo,0);
  fclose(file);
  const unsigned char expected[]={0xe0,0x4d,0x17,0x16,0x60,0x3c,0x07,0x5e,0xb0,0xc8,0xe1,0xe2,0x1c,0xf1,0x09,0x3a,
                                 0x66,0x4a,0xdc,0x52,0x49,0xef,0xab,0x39,0x6b,0xfa,0x08,0xd7,0xb0,0x9d,0x0c,0x3a};
  return ok && !memcmp(expected,digest.data(),sizeof(expected));
}
CSpriteUber* sprite(uint32_t handle){
  using UnitFromHandle=CWidget* (__fastcall *)(uint32_t);
  auto unit=reinterpret_cast<UnitFromHandle>(base+0x1d1550)(handle);
  auto s=unit?static_cast<CSpriteUber*>(unit->sprite):nullptr;
  if(!s || reinterpret_cast<uintptr_t>(s->vf_table)!=base+0x9647bc || !s->model_runtime)return nullptr;
  return s;
}
// The stored-time PreRender branch passes max(int16(sprite+0x2c),0)
 // to the sequence clock. Its evaluator writes clipStart + localMs to
 // time_states[index].stamp. Read that output on a later map-thread call.
void readEvaluated(const CSpriteUber& s,Actor& out) {
  out.clipStart=out.clipEnd=out.evaluatedStamp=0;
  const int cached=static_cast<int16_t>(s.cached_sequence_id);
  if(cached < -1)return; // -2 requests an engine refresh. PreRender maps -1 to sequence 0.
  const int id=cached==-1?0:cached;
  auto* complex=static_cast<CAnimComplex*>(s.model_runtime->anim_complex);
  if(!complex || !complex->time_states || unsigned(id)>=complex->sequence_count)return;
  const auto* provider=complex->sequence_provider;
  if(!provider || !provider->sequence_data || unsigned(id)>=provider->sequence_count)return;
  const auto& clip=provider->sequence_data[id];
  out.clipStart=clip.interval_start_ms;out.clipEnd=clip.interval_end_ms;
  out.evaluatedStamp=complex->time_states[id].stamp;
}
int invoke(void* context,const WarVKModuleArgV1* a,int32_t,WarVKModuleValueV1* out){
  out->kind=WARVK_RESULT_INT;out->i=-1;
  try{
    WarVKGameInfoV1 info{};
    if(service->getGameInfo(service->host,&info) || !info.isInGame)return WARVK_MODULE_E_STATE;
    if(!threadId)threadId=GetCurrentThreadId();
    if(GetCurrentThreadId()!=threadId || (epoch && epoch!=info.mapEpoch))return WARVK_MODULE_E_STATE;
    if(!channel){
      auto connected=std::make_unique<Channel>();
      auto key=Channel::token();
      if(key.empty() || !connected->open(key,false))return WARVK_MODULE_E_STATE;
      channel=std::move(connected);
    }
    const auto command=reinterpret_cast<uintptr_t>(context);
    if(command==0){
      if(!a[0].i || (actorHandle && uint32_t(a[0].i)!=actorHandle))return WARVK_MODULE_E_ARGUMENT;
      auto s=sprite(a[0].i);
      if(!s)return WARVK_MODULE_E_UNSUPPORTED;
      if(!actorHandle){
        actorHandle=a[0].i;epoch=info.mapEpoch;initialSprite=s;
        previousTime=s->anim_time_override_sec;previousOverride=s->anim_time_override_enabled;
      }
      channel->edit([&](auto& p){
        if(p.version!=3 || p.stopped)return;
        p.actor.handle=actorHandle;p.actor.epoch=epoch;
        for(int j=0;j<3;j++)p.actor.mapWorld[j]=a[j+1].r;
        out->i=1;
      });
      return WARVK_MODULE_OK;
    }
    if(!actorHandle)return WARVK_MODULE_E_STATE;
    if(command==1){
      channel->edit([&](auto& p){
        if(p.version!=3)return;
        if(!p.stopped)out->i=p.target.sequence;
        else if(initialSprite && sprite(actorHandle)==initialSprite){
          initialSprite->anim_time_override_sec=previousTime;
          initialSprite->anim_time_override_enabled=previousOverride;
          initialSprite=nullptr;
        }
      });
      return WARVK_MODULE_OK;
    }
    auto s=sprite(actorHandle);
    if(!s || s!=initialSprite)return WARVK_MODULE_E_STATE;
    // The front's camera starts at 1, time.frameIndex at 0. Both advance
    // exactly once in ObservePresent. The host also checks its own Present.
    const uint32_t gameFrame=uint32_t(a[1].i)+1;
    channel->edit([&](auto& p){
      if(p.stopped){s->anim_time_override_sec=previousTime;s->anim_time_override_enabled=previousOverride;return;}
      if(p.version!=3 || p.actor.handle!=actorHandle || uint32_t(a[0].i)!=p.target.sequence)return;
      // The engine truncates seconds * 1000. Use the midpoint of this integer ms.
      s->anim_time_override_sec=(float(p.target.phaseMs)+.5f)*.001f;
      s->anim_time_override_enabled=1;
      if(p.actor.appliedSample!=p.request){
        p.actor.appliedSample=p.request;p.actor.appliedFrame=gameFrame;
      }
      p.actor.observedFrame=gameFrame;p.actor.sequence=p.target.sequence;
      readEvaluated(*s,p.actor);
      p.actor.phaseMs=p.actor.evaluatedStamp>=p.actor.clipStart ?
          p.actor.evaluatedStamp-p.actor.clipStart : UINT32_MAX;
      p.actor.world[0]=s->x;p.actor.world[1]=s->y;p.actor.world[2]=s->z;
      p.actor.matrixValid=std::isfinite(s->uniform_scale);
      for(unsigned i=0;i<12;++i){
        const float v=s->world_matrix_3x4[i];
        p.actor.matrixValid&=std::isfinite(v);
        p.actor.spriteMatrix[i]=std::isfinite(v)?v:0.f;
      }
      p.actor.uniformScale=std::isfinite(s->uniform_scale)?s->uniform_scale:0.f;
      p.record();
      out->i=int32_t(p.request);
    });
    return WARVK_MODULE_OK;
  }catch(...){return WARVK_MODULE_E_STATE;}
}
void shutdown(void*){
  // The map epoch may already have ended. Never dereference a former unit.
  if(channel){try{channel->edit([](auto& p){p.stopped=1;});}catch(...){}}
  channel.reset();actorHandle=epoch=threadId=0;initialSprite=nullptr;
}
const WarVKModuleCommandV1 commands[]={
  {"wvk_film.register","drrr",WARVK_RESULT_INT,invoke,nullptr},
  {"wvk_film.sequence","",WARVK_RESULT_INT,invoke,reinterpret_cast<void*>(1)},
  {"wvk_film.pose","ii",WARVK_RESULT_INT,invoke,reinterpret_cast<void*>(2)}};
const WarVKModuleDescV1 module={1,"wvk_film","0.1",commands,3,shutdown,nullptr};
}
extern "C" __declspec(dllexport) int __cdecl WarVKModuleInit(const WarVKModuleHostV1* host,const WarVKModuleDescV1** desc){
  auto game=GetModuleHandleW(L"Game.dll");
  wchar_t sandbox[32]{};
  GetEnvironmentVariableW(L"WARVK_D3D9_GAME",sandbox,32);
  if(!host || !desc || host->abiVersion!=1 || host->structSize<sizeof(*host) || !game ||
     std::wstring(sandbox)!=L"sandbox-isolated-v1")return WARVK_MODULE_E_DENIED;
  try{if(warvk::film_actor::Channel::token().empty() || !knownGame(game))return WARVK_MODULE_E_UNSUPPORTED;}
  catch(...){return WARVK_MODULE_E_ARGUMENT;}
  service=host;base=reinterpret_cast<uintptr_t>(game);*desc=&module;
  return WARVK_MODULE_OK;
}
