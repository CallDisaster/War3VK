#pragma once
#include "nextgen_config.h"
#include "film_actor_capture.h"
#include "../../../../src/d3d9/war3/effects/war3_effect_scene.h"
namespace warvk::cinema {
class Timeline {
  struct Key {double time; Json value;};
  using Track=std::vector<Key>;
  std::map<std::pair<std::string,std::string>,Track> tracks;
  Json base;
  bool direct;
public:
  explicit Timeline(const Config& config);
  Look evaluate(double time) const;
};
using SceneCamera=dxvk::war3::effects::scene::Camera;
void cinematicCamera(SceneCamera& camera,const CameraSettings& settings);
struct PngTiming;
class CinematicDirector {
public:
  explicit CinematicDirector(const Config& config);
  void configure(const Config& config,Timeline next);
  Look begin(const Config& config);
  std::unique_ptr<FilmActorCapture> actor;
  bool wantsFrame(uint32_t camera=0,uint32_t present=0);
  bool willCapture() const { return capture.enabled && !done && warmed >= capture.warmup; }
  double frameTime() const { return time; }
  void writeFrame(const uint8_t* bgra,uint32_t width,uint32_t height,uint64_t serial,uint64_t finiteComponents=0, PngTiming* png=nullptr);
  void captureError(const std::exception& e);
  ~CinematicDirector();
private:
  void manifest(bool complete);
  Timeline timeline;
  CaptureSettings capture;
  Clock::time_point origin;
  double time=0;
  uint32_t warmed=0;
  struct Frame {uint64_t serial; double time;uint32_t width,height;uint64_t finiteComponents;};
  struct ActorFrame {film_actor::Packet packet; uint32_t draws,casters;};
  std::vector<Frame> frames;
  std::vector<ActorFrame> actorFrames;
  std::string failure;
  bool done=false,failed=false,ownsDirectory=false;
};
}
