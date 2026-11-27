#pragma once
#include "sky_atmosphere_pass.h"
#include "volumetric_clouds_pass.h"
#include "cloud_trace.h"
#include "gltf_scene_pass.h"
#include "cinematic_director.h"
#include "../rt/film_timers.h"
#include "../../../../src/d3d9/war3/effects/war3_effect_scene.h"
namespace warvk::cinema {
using Camera=dxvk::war3::effects::scene::Camera;
class NextGenRuntime {
public:
  static std::optional<Config> openConfig(uint32_t gamePid);
  std::unique_ptr<CloudTrace> traceOwner,radianceExport,termExport,skyMeter;
  fs::path skyMeterDirectory;
  Image hdrWorld,hdrLinear,hdrBloom,hdrGlare,nativeInput,exposureMeter;
  float opticalExposure=1,hdrBloomStrength=0;
  struct MistShadow {
    Rc<DxvkImageView> depth;
    std::array<Matrix4,4> matrices{};
    uint32_t count=0;
    float sunAgreement=-1;
  } mistShadow;
  Image fogGrid;
  void applyMist();
  bool hdrActive=false;
  const Rc<DxvkImageView>& worldColor(const Rc<DxvkImageView>& game) const {
    return hdrActive && world && !afterUiBoundary ? hdrWorld.target : game;
  }
  void beginHdr(const Rc<DxvkImageView>& color);
  void gradeHdr(const Rc<DxvkImageView>& display);
  void exportLighting();
  void finishLightingExport();
  CloudTrace* trace=nullptr;
  uint32_t traceFrame=0,traceFirst=1;
  bool lateTrace=false;
  void captureLateTrace(const Rc<DxvkImage>& color);
  NextGenRuntime(Config c,const Rc<DxvkDevice>& d,const Rc<DxvkContext>& ctx);
  bool enabled() const {return config.current.enabled;}
  void beginFrame();
  void grade(const Rc<DxvkImageView>& color);
  void enqueueFiniteReadback();
  uint64_t verifyFiniteReadback() const;
  bool camera(const Camera& camera);
  void prepareSky();
  void preWater(const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth);
  void resolve(scene::FramePacket& frame,scene::ShadowPacket& shadow,uint32_t width,uint32_t height);
  void compose(const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth);
  std::unique_ptr<rt::FilmTimers> timerOwner;
  rt::FilmTimers* timers = nullptr; // only during a captured world frame
  ConfigWatch config;
  CinematicDirector director;
  CinemaGpu gpu;
  SkyAtmospherePass sky;
  VolumetricCloudsPass clouds;
  GltfScenePass gltf;
  // The transport owner keeps this packet alive until FrameEnd or SessionReset.
  // At the first water draw it contains exactly the records received so far.
  const scene::ShadowPacket* frameShadow=nullptr;
  bool preWaterDone=false, afterUiBoundary=false;
  // The scene is read on the first frame, not when the device opens: a dressed set takes
  // seconds to read, and the game's side gives the device five to answer.
  bool sceneLoaded=false;
  Camera drawCamera{};
  Rc<DxvkBuffer> readback;
  struct FloatReadback { Rc<DxvkBuffer> buffer; bool half=false; };
  std::vector<FloatReadback> floatReadbacks;
  uint64_t mapEpoch=0;
  Look look;
  bool validCamera=false, world=false;
};
}
