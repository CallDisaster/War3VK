#pragma once
#include "film_actor_clock.h"
#include <chrono>
#include <cmath>

namespace warvk::cinema {
// The director owns the sample. Draw and camera evidence expire at Present.
class FilmActorCapture {
  using Clock=std::chrono::steady_clock;
  film_actor::Channel channel;
  Clock::time_point requested,writing;
  uint32_t first=0,epoch=0,previous=0,publishMs=0,waitMs=0,actorHandle=0;
  uint32_t actorDraws=0,acceptedCasters=0;
  bool waiting=false;
public:
  film_actor::Packet matched{},observed{};
  uint32_t lastCamera=0,lastPresent=0;
  FilmActorCapture(double start,double fps,uint32_t writeLimit,uint32_t waitLimit)
  : publishMs(writeLimit),waitMs(waitLimit) {
    const double f=start*24;
    if(fps!=24 || !std::isfinite(f) || f<10020 || f>100000000 || std::abs(f-std::round(f))>1e-6)
      throw std::runtime_error("film actor requires absolute 24 fps grid in ending");
    first=uint32_t(std::round(f));
    auto key=film_actor::Channel::token();
    if(key.empty() || !channel.open(key,true))throw std::runtime_error("film actor requires a fresh probe session");
    channel.edit([&](auto& p){p={};p.version=3;p.request=1;p.target=film_actor::sample(first);});
    requested=Clock::now();
  }
  void beginWorld() {
    actorDraws=acceptedCasters=0;
    channel.edit([&](auto& p){actorHandle=p.actor.handle;});
  }
  void submitted(uint32_t handle,bool accepted) {
    if(handle && handle==actorHandle){++actorDraws;acceptedCasters+=accepted;}
  }
  bool match(uint32_t camera,uint32_t presentFrame) {
    film_actor::Packet p;
    channel.edit([&](auto& shared){
      observed=static_cast<const film_actor::Packet&>(shared);
      p=shared.atFrame(camera);
    });
    lastCamera=camera;lastPresent=presentFrame;
    if(!waiting){waiting=true;requested=Clock::now();}
    if(p.stopped || (epoch && p.actor.epoch!=epoch))throw std::runtime_error("film actor session changed");
    if(Clock::now()-requested>std::chrono::milliseconds(waitMs))
      throw std::runtime_error("film actor timed out waiting for registered pose and matching world draw");
    if(!actorDraws || !film_actor::matches(p,camera,presentFrame,previous,epoch))return false;
    epoch=p.actor.epoch;matched=p;writing=Clock::now();return true;
  }
  bool owns(uint32_t handle) const{return handle && handle==actorHandle;}
  uint32_t casters() const{return acceptedCasters;}
  uint32_t draws() const{return actorDraws;}
  void checkPublication() const {
    if(Clock::now()-writing>std::chrono::milliseconds(publishMs))
      throw std::runtime_error("film actor PNG deadline exceeded");
  }
  template<class Publish> void commit(bool done, Publish publish) {
    channel.edit([&](auto& p){
      if(p.request!=matched.request || p.stopped || p.actor.epoch!=epoch)
        throw std::runtime_error("film actor peer lost before commit");
      // The durable manifest is the commit record. Verify the peer before publishing.
      publish();
      p.committed=p.request;
      if(done)p.stopped=1;
      else{++p.request;p.target=film_actor::sample(first+p.committed);}
    });
    previous=matched.actor.observedFrame;requested=Clock::now();
  }
  void stop() noexcept{try{channel.edit([](auto& p){p.stopped=1;});}catch(...){}}
};
}
