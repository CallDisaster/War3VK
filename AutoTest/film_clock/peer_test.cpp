// Exercise the shipping map-module reader in a PE32 process. This synthetic
// owner uses the engine's typed layouts; no game DLL is loaded into it.
#include "actor_module.cpp"

int main(){
  using namespace warvk::film_actor;
  static_assert(sizeof(void*)==4);
  Channel peer;
  if(!peer.open(Channel::token(),false))return 1;
  CSpriteUber model{};
  CModelAnimController runtime{};
  CAnimComplex control{};
  CAnimSequenceProvider provider{};
  std::array<AnimationSequenceData,24> clips{};
  std::array<AnimationTimeState,24> times{};
  model.model_runtime=&runtime;
  runtime.anim_complex=&control;
  control.sequence_provider=&provider;
  control.sequence_count=provider.sequence_count=24;
  control.time_states=times.data();provider.sequence_data=clips.data();
  clips[23].interval_start_ms=352000;clips[23].interval_end_ms=356000;
  clips[22].interval_start_ms=340000;clips[22].interval_end_ms=351000;
  Actor observed{};
  model.cached_sequence_id=-2;
  readEvaluated(model,observed);
  if(observed.clipStart || observed.evaluatedStamp)return 2;
  model.cached_sequence_id=-1;
  clips[0].interval_start_ms=1500;clips[0].interval_end_ms=3000;times[0].stamp=1734;
  readEvaluated(model,observed);
  if(observed.clipStart!=1500 || observed.evaluatedStamp!=1734)return 5;
  model.cached_sequence_id=24;
  readEvaluated(model,observed);
  if(observed.clipEnd)return 3;
  bool valid=false;
  peer.edit([&](auto& p){
    if(p.version!=3 || p.request!=1 || p.target.sequence!=23 || p.target.phaseMs!=500)return;
    model.cached_sequence_id=22;
    times[22].stamp=340500;
    auto& a=p.actor;
    a.handle=42;a.epoch=1;a.appliedSample=1;a.appliedFrame=6;a.observedFrame=7;
    a.sequence=p.target.sequence;a.phaseMs=p.target.phaseMs;
    readEvaluated(model,a);
    if(matches(p,7,7,0,1))return;  // An echo of the right local phase in the wrong clip.
    model.cached_sequence_id=23;
    times[23].stamp=352499;
    readEvaluated(model,a);
    if(matches(p,7,7,0,1))return;
    times[23].stamp=352500;
    readEvaluated(model,a);
    p.record();
    p.actor.observedFrame=10;p.record();
    valid=matches(p.atFrame(7),7,7,0,1) && !matches(p,7,7,0,1);
  });
  return valid?0:4;
}
