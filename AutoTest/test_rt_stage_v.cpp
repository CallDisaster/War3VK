#include "../tools/render_host/dxvk_core/nextgen/film_actor_clock.h"
#include <cstdio>
using namespace warvk::film_actor;

int main(){
  const auto mid=sample(426*24),hold=sample(432*24);
  if(mid.sequence!=22 || mid.phaseMs!=5500 || hold.sequence!=23 || hold.phaseMs!=500)return 1;
  for(uint32_t f=10020;f<=10620;++f){
    auto now=sample(f),next=sample(f+1),end=sample(f+24);
    if(next.timeMs-now.timeMs<41 || next.timeMs-now.timeMs>42 || end.timeMs-now.timeMs!=1000)return 2;
    if(f>=10092 && f<10356 && (now.sequence!=22 || now.phaseMs!=now.timeMs-420500))return 3;
  }
  if(sample(10056).phaseMs || sample(10356).phaseMs || sample(10452).phaseMs)return 4;
  Packet p{};p.version=3;p.request=1;p.target=mid;p.actor={7,2,1,12,13,22,5500,{},{},340000,351000,345500}; 
  if(!matches(p,13,13,0,2))return 5;
  if(matches(p,12,13,0,2)||matches(p,13,14,0,2)||matches(p,13,13,13,2)||matches(p,13,13,0,3))return 6;
  p.actor.appliedFrame=13;if(matches(p,13,13,0,2))return 7;
  p.actor.appliedFrame=12;p.actor.phaseMs=0;if(matches(p,13,13,0,2))return 8;
  p.actor.phaseMs=5500;p.stopped=1;if(matches(p,13,13,0,2))return 9;
  p.stopped=0;p.actor.evaluatedStamp=340000;if(matches(p,13,13,0,2))return 10;
  p.actor.evaluatedStamp=345500;p.actor.clipStart=352000;if(matches(p,13,13,0,2))return 11;
  Mailbox mailbox{};static_cast<Packet&>(mailbox)=p;
  mailbox.actor.clipStart=340000;mailbox.record();
  mailbox.actor.observedFrame=15;mailbox.record();
  if(!matches(mailbox.atFrame(13),13,13,0,2) || matches(mailbox.atFrame(14),14,14,0,2))return 12;
  mailbox.actor.observedFrame=77;mailbox.record(); // 77 reuses the slot of 13.
  if(matches(mailbox.atFrame(13),13,13,0,2))return 13;
  std::puts("601 ending samples, cue boundaries, fresh-frame and held-pose checks passed");
}
