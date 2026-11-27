#include "../tools/render_host/dxvk_core/nextgen/cinematic_director.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

using namespace warvk::cinema;
namespace film = warvk::film_actor;

void require(bool value,const char* reason){
  if(!value)throw std::runtime_error(reason);
}
int main(int argc,char** argv){
  if(argc!=5)return 64;
  try{
    Config cfg{};
    cfg.source=parseJson("{}");
    cfg.timeline=parseJson("[]");
    auto& c=cfg.capture;
    c.enabled=c.actorClock=true;c.fps=24;c.start=std::stod(argv[2]);
    c.maxFrames=3;c.warmup=2;c.output=std::filesystem::absolute(argv[1]);
    std::string mode=argv[3];const auto lag=std::chrono::milliseconds(std::stoi(argv[4]));
    if(mode=="cross")c.maxFrames=1;
    c.actorWriteMs=mode=="slow"?8:3000;c.actorWaitMs=mode=="missing"?15:3000;
    CinematicDirector director(cfg);
    film::Channel peer;require(peer.open(film::Channel::token(),false),"cannot open production channel");
    const auto draw=[&](uint32_t tick){
      director.begin(cfg);director.actor->beginWorld();director.actor->submitted(42,true);
      return director.wantsFrame(tick,tick);
    };
    require(!draw(1) && !draw(2),"warm-up consumed a sample");
    if(mode=="cross"){
      std::ofstream(c.output/"channel-ready")<<"1";
      for(unsigned attempt=0;attempt<600;attempt++){
        if(draw(7)){
          const uint8_t pixel[]={4,5,6,255};
          director.writeFrame(pixel,1,1,7);
          return 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
      }
      throw std::runtime_error("PE32 map peer never published the evaluated clip");
    }
    if(mode=="missing"){
      require(!draw(3),"missing actor started a capture");
      std::this_thread::sleep_for(std::chrono::milliseconds(28));
      require(!draw(3),"missing actor captured");
      return 0;
    }
    uint32_t game=3;
    for(uint32_t i=0;i<3;++i){
      peer.edit([&](auto& p){
        require(p.request==i+1 && p.committed==i,"commit advanced on a wait");
        p.actor.handle=42;p.actor.epoch=9;p.actor.sequence=p.target.sequence;
        p.actor.phaseMs=p.target.phaseMs;p.actor.appliedSample=p.request;
        p.actor.clipStart=p.target.sequence==22?340000:352000;
        p.actor.clipEnd=p.target.sequence==22?351000:356000;
        p.actor.evaluatedStamp=p.actor.clipStart+p.target.phaseMs;
        p.actor.appliedFrame=game;p.actor.observedFrame=game;
      });
      require(!draw(game),"captured before a later owner frame");
      peer.edit([&](auto& p){
        p.actor.observedFrame=game+1;p.record();
        if(lag.count()){p.actor.observedFrame=game+4;p.record();}
      });
      director.begin(cfg);director.actor->beginWorld();director.actor->submitted(41,true);
      require(!director.wantsFrame(game+1,game+1),"captured an unrelated unit");
      director.actor->submitted(42,true);
      require(!director.wantsFrame(game+1,game+2),"accepted stale game camera");
      require(draw(game+1),"refused matching frame");
      if(lag.count())std::this_thread::sleep_for(lag);
      uint8_t pixels[16]={0,0,255,255,0,255,0,255,255,0,0,255,255,255,255,255};
      try{
        if(mode=="lost-peer")peer.edit([](auto& p){p.stopped=1;});
        director.writeFrame(pixels,2,2,game+1);
      }catch(const std::exception& e){
        director.captureError(e);
        if(mode=="slow" || mode=="lost-peer")return 0;
        throw;
      }
      require(mode!="slow" && mode!="lost-peer","published after deadline or peer loss");
      if(mode=="kill"){
        std::ofstream(c.output/"first-committed")<<"1";
        std::this_thread::sleep_for(std::chrono::seconds(12));
        return 25;
      }
      game+=2;
    }
    return 0;
  }catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
}
