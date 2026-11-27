#pragma once
#include "nextgen_json.h"
#include <chrono>
#include <array>
#include <optional>
#include <functional>
#include "../../../../src/util/util_matrix.h"

namespace warvk::cinema {
namespace fs = std::filesystem;
using dxvk::Vector4;
using dxvk::Matrix4;
using Clock = std::chrono::steady_clock;
// std140, row_major. Keep corresponding fields in war3_cinematic_frame.glsl.
struct alignas(16) FrameUniform {
  Matrix4 viewProj, invViewProj, previousViewProj;
  Vector4 eyeTime, viewport, depthRange;
  Vector4 sun, sunTint, moon, night;
  Vector4 atmosphere, altitude, aerial;
  Vector4 cloudLayer, cloudWind, cloudTint, cloudShadow, cloudPhase, cloudQuality, valley, cirrus;
  Vector4 grade, film, lift, gamma, gain;
};
static_assert(sizeof(FrameUniform) == 3*64 + 23*16);
struct CameraSettings {
  bool enabled = false, legacyMirror = false;
  Vector4 eye{0,-1000,350,1}, target{0,0,300,1}, up{0,0,1,0};
  float fov = 60, nearZ = 4, farZ = 25000, roll = 0;
};
struct FireLight { Vector4 positionRadius,colorIntensity; float range=0,flicker=0,frequency=4,phase=0; };
struct SpectralSettings { Vector4 air,aerosol,layer,camera,profile,sulfate; };
struct CatalogSettings {
  fs::path atlas;
  float latitude=29.6f,sidereal=17.6f,north=90,epoch=2000;
  Vector4 airglow{200,45,45,.000035f}; // zenith Rayleighs, continuum cd/m2
  float intensity=1,halpha=1,layerKm=95,psf=.32f,saturation=1,contrast=1;
  // Exposure at the reference meter reading, adaptation slope, reference lux,
  // and additional illumination from the celestial sky in the night branch.
  Vector4 nightLaw{-3.7f,.95f,.000001f,.003482f};
  float nightJoinWidth=.12f;
  float zodiacalPoleS10=60,scatteredStarlightScale=1;
  bool figures=false,photographic=false,pointSources=true;
};
struct CloudSeaSettings {Vector4 shape, boundary;};
struct MistVolume { Vector4 centerSigma,radiiShape,rotationFeather; };
struct MistSettings {
  std::array<MistVolume,8> volumes{};
  Vector4 medium{}; // count, HG g, beam scale, integration limit in world units
  bool unshadowedControl=false;
};
struct Look {
  std::optional<CatalogSettings> catalog;
  std::optional<MistSettings> mist;
  std::optional<SpectralSettings> spectral;
  bool spectralMeter=false;
  float cloudDiagnostic=0;
  // Billow diameter and relief in metres, extinction per metre, upper-bank depth in metres.
  std::optional<CloudSeaSettings> sea;
  Vector4 exposureLaw{}; // anchor EV, k, reference lux, illuminance mode
  std::optional<std::array<FireLight,4>> fires;
  std::optional<Vector4> lightReference;
  // Samples per surface; code 8 selects the D2 migration control.
  int skySamples=96,term=0;
  bool writeTerm=true;
  float skyScale=1,skySpecularScale=1,bounceScale=1,ambientFloor=0,shoulder=1,silhouette=0,reconstruction=1;
  int coverageSamples=4;
  bool coverageEdgesOnly=false;
  float coverageCenterWeight=0;
  Vector4 keyTint{1,1,1,0},fillTint{1,1,1,0};
  FrameUniform u{};
  CameraSettings camera;
  bool clouds = false, fullRes = false, sky = true, volumetricOverride = false;
  float sunElevation = 2.5f, sunAzimuth = 90, sunTime = 6, bloom = 0;
  // What the legacy shadow pass is given, when a shot sets it apart from the sky's sun: the
  // elevation its shadows are cast from (below -900: the sun's own), how dark they are
  // (negative: the pass's default) and its sun brightness (negative: derived from the sky's).
  float shadowElevation = -1000, shadowStrength = -1, legacySun = -1;
  Vector4 volume{1,0.25f,0.08f,0}, volumeTint{1,0.9f,0.8f,0};
};
struct CaptureSettings {
  bool enabled = false, verifyFinite = false, actorClock = false;
  uint32_t actorWriteMs=5000, actorWaitMs=45000;
  fs::path output;
  double fps = 60, start = 0, end = 0;
  uint32_t maxFrames = 0, warmup = 4;
};
struct Config {
  bool enabled = false, hot = false, hideUi = false, rayDirect = false, actorOnly = false;
  fs::path path, shaderDir, compiler, scenePath, timelinePath;
  Json source, scene, timeline;
  Vector4 sceneReference{};
  Look look;
  CaptureSettings capture;
  double scrub = -1;
};
float scalar(const Json& object, const char* name, float value, float low, float high);
Vector4 vector(const Json& object, const char* name, Vector4 value, unsigned count = 3);
Look decodeLook(const Json& json,bool direct=false);
Config loadConfig(const fs::path& path);
fs::path discoverConfig(uint32_t gamePid);
struct ConfigWatch {
  Config current;
  uint64_t revision = 1;
  explicit ConfigWatch(Config c);
  bool sceneChanged(const Config& candidate) const;
  bool poll(const std::function<void(const Config&)>& validate);
private:
  Clock::time_point next{};
  std::map<fs::path, fs::file_time_type> stamps;
  fs::file_time_type acceptedSceneStamp{};
  std::string failedRevision;
  void watch();
};
}
