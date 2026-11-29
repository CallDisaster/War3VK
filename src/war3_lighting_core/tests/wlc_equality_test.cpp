// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
//
// The lighting core against WarVK's own code: the same inputs must give
// bit-identical results. Built with the x64 render host's compiler and flags
// together with the originals (src/d3d9/d3d9_war3_csm.cpp,
// war3/effects/war3_sun_cycle.h); see build_equality_test.py.
//
// The original CSM reads WARVK_CSM_OBLIQUE, WARVK_CSM_OBLIQUE_DIST and
// WARVK_CSM_OBLIQUE_MIN_DEG once per process. This test reads the same
// variables into the core's config, so each environment is one run.

#include "d3d9_war3_csm.h"
#include "war3/effects/war3_sun_cycle.h"

#include "war3/render/war3_shadow_alpha_cascade_contract.h"
#include "war3/render/war3_point_shadow_cpu_plan.h"
#include "d3d9_war3_light.h"

#include "../wlc_caster.h"
#include "../wlc_csm.h"
#include "../wlc_point.h"
#include "../wlc_receiver.h"
#include "../wlc_sun.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace dxvk { Logger Logger::s_instance("wlc_equality_test.log"); }

namespace wl = war3_lighting;

namespace {

int g_failures = 0;
long g_checked = 0;
// Coverage: frames with cascades, with the oblique fit, with a moved plane.
long g_csmFrames = 0, g_obliqueFrames = 0, g_z0Moves = 0;

template <typename A, typename B>
void Same(const A& a, const B& b, const char* what, int scenario, int frame) {
  static_assert(sizeof(A) == sizeof(B), "compared fields differ in size");
  ++g_checked;
  if (std::memcmp(&a, &b, sizeof(A)) != 0) {
    if (g_failures < 40)
      std::printf("DIFF %s scenario=%d frame=%d\n", what, scenario, frame);
    ++g_failures;
  }
}

wl::Mat4 ToCore(const dxvk::Matrix4& m) {
  wl::Mat4 out;
  std::memcpy(&out, &m, sizeof(out));
  return out;
}

wl::Vec4 ToCore(const dxvk::Vector4& v) { return wl::Vec4(v.x, v.y, v.z, v.w); }

// A War3 camera (W1: fovY = 0.4902613 * fov, P00 = 0.5625 * P11), D3D LH,
// or the editor's right-handed lens (XMMatrixPerspectiveFovRH, LookAtRH).
struct Lens {
  bool rightHanded = false;
  float fovY = 0.4902613f * 70.0f * 3.14159265f / 180.0f;
  float aspect = 16.0f / 9.0f;
  float nearZ = 100.0f, farZ = 5000.0f;
};

void MakeCamera(float tx, float ty, float tz, float rotDeg, float aoaDeg, float distance, const Lens& lens,
                dxvk::Matrix4& view, dxvk::Matrix4& proj) {
  const float rot = rotDeg * 3.14159265f / 180.0f, aoa = aoaDeg * 3.14159265f / 180.0f;
  const float fx = std::cos(rot) * std::cos(aoa), fy = std::sin(rot) * std::cos(aoa), fz = std::sin(aoa);
  const float ex = tx - distance * fx, ey = ty - distance * fy, ez = tz - distance * fz;
  // right = normalize(f x z), up = right x f
  float rx = fy, ry = -fx, rz = 0.0f;
  const float rl = std::sqrt(rx * rx + ry * ry);
  rx /= rl; ry /= rl;
  const float ux = ry * fz - rz * fy, uy = rz * fx - rx * fz, uz = rx * fy - ry * fx;
  float zx = fx, zy = fy, zz = fz;  // view-space +z along f (LH)
  if (lens.rightHanded) { zx = -fx; zy = -fy; zz = -fz; rx = -rx; ry = -ry; }
  view = dxvk::Matrix4();
  view[0] = dxvk::Vector4(rx, ux, zx, 0.0f);
  view[1] = dxvk::Vector4(ry, uy, zy, 0.0f);
  view[2] = dxvk::Vector4(rz, uz, zz, 0.0f);
  view[3] = dxvk::Vector4(-(ex * rx + ey * ry + ez * rz), -(ex * ux + ey * uy + ez * uz),
                          -(ex * zx + ey * zy + ez * zz), 1.0f);
  const float p11 = 1.0f / std::tan(lens.fovY * 0.5f), p00 = p11 / lens.aspect;
  proj = dxvk::Matrix4();
  proj[0] = dxvk::Vector4(p00, 0, 0, 0);
  proj[1] = dxvk::Vector4(0, p11, 0, 0);
  if (lens.rightHanded) {
    const float q = lens.farZ / (lens.nearZ - lens.farZ);
    proj[2] = dxvk::Vector4(0, 0, q, -1.0f);
    proj[3] = dxvk::Vector4(0, 0, q * lens.nearZ, 0);
  } else {
    const float q = lens.farZ / (lens.farZ - lens.nearZ);
    proj[2] = dxvk::Vector4(0, 0, q, 1.0f);
    proj[3] = dxvk::Vector4(0, 0, -q * lens.nearZ, 0);
  }
}

float EnvFloat(const char* name, float fallback) {
  const char* v = std::getenv(name);
  return v && *v ? float(std::atof(v)) : fallback;
}

// ---- CSM ----------------------------------------------------------------

struct CsmScenario {
  dxvk::War3CsmFitMode fit;
  uint32_t cascades;
  float stableSnap;
  float farExtension;
  Lens lens;
  float startX, startY, groundZ;
  int lightPath;  // 0 sun day, 1 near-vertical sweep, 2 fixed low, 3 zero then valid
  bool groundHints;
};

dxvk::Vector4 LightFor(int path, int frame) {
  const float t = float(frame) / 240.0f;
  switch (path) {
    case 0: {  // a day's sun: azimuth east to west, elevation 0..60..0 degrees
      const float az = -t * 3.14159265f, el = std::sin(t * 3.14159265f) * 1.047f + 0.02f;
      return dxvk::Vector4(-std::cos(el) * std::cos(az), -std::cos(el) * std::sin(az), -std::sin(el), 0.0f);
    }
    case 1: {  // around the zenith, crossing the 0.95 helper switch
      const float el = 1.20f + 0.37f * std::sin(t * 6.2831853f);
      const float az = 0.3f + t;
      return dxvk::Vector4(-std::cos(el) * std::cos(az), -std::cos(el) * std::sin(az), -std::sin(el), 0.0f);
    }
    case 2:
      return dxvk::Vector4(-0.95f, 0.2f, -0.05f + 0.0001f * float(frame), 0.0f);
    default:
      return frame < 3 ? dxvk::Vector4(0.0f) : dxvk::Vector4(0.3f, -0.4f, -0.8f, 0.0f);
  }
}

void RunCsmScenario(int index, const CsmScenario& s) {
  dxvk::War3CsmCalculator original;
  wl::CsmCalculator core;
  dxvk::War3CsmConfig oc;
  oc.cascadeCount = s.cascades;
  oc.stableSnap = s.stableSnap;
  oc.farCasterDepthExtension = s.farExtension;
  oc.fitMode = s.fit;
  wl::CsmConfig cc;
  cc.cascadeCount = s.cascades;
  cc.stableSnap = s.stableSnap;
  cc.farCasterDepthExtension = s.farExtension;
  cc.fitMode = s.fit == dxvk::War3CsmFitMode::TightAabb ? wl::CsmFitMode::TightAabb : wl::CsmFitMode::StableSphere;
  {
    const char* v = std::getenv("WARVK_CSM_OBLIQUE");
    cc.oblique = !v || !*v || std::atoi(v) > 0;
    cc.obliqueTargetDistance = EnvFloat("WARVK_CSM_OBLIQUE_DIST", 1650.0f);
    cc.obliqueMinDegrees = EnvFloat("WARVK_CSM_OBLIQUE_MIN_DEG", 2.0f);
  }

  for (int frame = 0; frame < 240; ++frame) {
    const float pan = float(frame) * 7.3f;
    dxvk::War3WorldCameraState camera;
    camera.valid = true;
    camera.frameSerial = uint64_t(1000 + frame);
    MakeCamera(s.startX + pan, s.startY - pan * 0.4f, s.groundZ, 90.0f + float(frame % 50) * 0.2f,
               304.0f - float(frame % 30) * 0.3f, 1650.0f + float(frame % 17) * 20.0f, s.lens,
               camera.view, camera.proj);
    if (s.groundHints && frame % 4 == 0) {
      const float z = s.groundZ + 30.0f * std::sin(float(frame) * 0.1f);
      original.SetObliqueGroundHint(z, camera.frameSerial);
      core.SetGroundHint(z, camera.frameSerial);
    }
    const dxvk::Vector4 light = LightFor(s.lightPath, frame);
    const dxvk::War3CsmData a = original.Compute(camera, light, oc);

    wl::CsmCamera cam;
    cam.valid = camera.valid;
    cam.frameSerial = camera.frameSerial;
    cam.view = ToCore(camera.view);
    cam.proj = ToCore(camera.proj);
    cam.invView = ToCore(dxvk::inverse(camera.view));
    cam.invProj = ToCore(dxvk::inverse(camera.proj));
    const wl::CsmData b = core.Compute(cam, ToCore(light), cc);

    g_csmFrames += b.cascadeCount > 0;
    g_obliqueFrames += b.oblique;
    g_z0Moves += b.events.obliqueZ0Changed;
    Same(a.cascadeCount, b.cascadeCount, "cascadeCount", index, frame);
    Same(a.lightDirection, b.lightDirection, "lightDirection", index, frame);
    Same(a.worldUp, b.worldUp, "worldUp", index, frame);
    for (uint32_t c = 0; c < a.cascadeCount && c < 4; ++c) {
      Same(a.cascades[c].lightViewProj, b.cascades[c].lightViewProj, "lightViewProj", index, frame);
      Same(a.cascades[c].splitNear, b.cascades[c].splitNear, "splitNear", index, frame);
      Same(a.cascades[c].splitFar, b.cascades[c].splitFar, "splitFar", index, frame);
      Same(a.cascades[c].snappedCenterLightSpace, b.cascades[c].snappedCenterLightSpace, "snappedCenter", index, frame);
      Same(a.cascades[c].texelSize, b.cascades[c].texelSize, "texelSize", index, frame);
    }
  }
}

void TestCsm() {
  Lens game;
  Lens editor;
  editor.rightHanded = true;
  editor.fovY = 0.785398163f;
  editor.aspect = 1.6f;
  editor.nearZ = 1.0f;
  editor.farZ = 1000000.0f;
  Lens editorGame = editor;
  editorGame.fovY = 0.4902613f * 70.0f * 3.14159265f / 180.0f;
  editorGame.aspect = 16.0f / 9.0f;
  editorGame.nearZ = 100.0f;
  editorGame.farZ = 5000.0f;
  const std::vector<CsmScenario> scenarios = {
      {dxvk::War3CsmFitMode::StableSphere, 4, 1.0f, 0.0f, game, -5448.5f, 3321.8f, 560.0f, 0, true},
      {dxvk::War3CsmFitMode::StableSphere, 4, 1.0f, 400.0f, game, 7000.0f, -7000.0f, 128.0f, 0, false},
      {dxvk::War3CsmFitMode::TightAabb, 4, 1.0f, 0.0f, game, 0.0f, 0.0f, 0.0f, 0, true},
      {dxvk::War3CsmFitMode::StableSphere, 3, 0.0f, 0.0f, game, 1200.0f, 800.0f, 256.0f, 1, true},
      {dxvk::War3CsmFitMode::StableSphere, 4, 1.0f, 0.0f, game, -3000.0f, 2000.0f, 0.0f, 2, false},
      {dxvk::War3CsmFitMode::StableSphere, 2, 1.0f, 0.0f, game, 500.0f, 500.0f, 64.0f, 3, false},
      {dxvk::War3CsmFitMode::StableSphere, 4, 1.0f, 0.0f, editor, -2000.0f, -1500.0f, 300.0f, 0, true},
      {dxvk::War3CsmFitMode::TightAabb, 4, 1.0f, 200.0f, editorGame, 3500.0f, -2500.0f, 420.0f, 1, false},
      {dxvk::War3CsmFitMode::StableSphere, 1, 1.0f, 0.0f, editorGame, 0.0f, 0.0f, 0.0f, 0, true},
  };
  for (size_t i = 0; i < scenarios.size(); ++i)
    RunCsmScenario(int(i), scenarios[i]);
}

// ---- Sun ----------------------------------------------------------------

struct SettingsPair {
  dxvk::War3RenderSettings original;
  wl::LightingSettings core;
};

SettingsPair Pair() {
  SettingsPair p;
  return p;
}

// Copies the fields the sun reads from the original settings into the core's.
void Mirror(SettingsPair& p) {
  const auto& o = p.original;
  auto& c = p.core;
  c.sun.enabled = o.sun.enabled;
  c.sun.direction = ToCore(o.sun.direction);
  c.sun.color = ToCore(o.sun.color);
  c.sun.intensity = o.sun.intensity;
  c.shadows.strength = o.shadows.strength;
  c.shadows.altitudeMode = wl::ShadowAltitudeMode(uint8_t(o.shadows.altitudeMode));
  c.shadows.shadowLengthScale = o.shadows.shadowLengthScale;
  c.shadows.shadowMaxLengthScale = o.shadows.shadowMaxLengthScale;
  c.shadows.nightShadowScale = o.shadows.nightShadowScale;
  c.shadows.lockSun = o.shadows.lockSun;
  c.shadows.lockSunTime = o.shadows.lockSunTime;
  const auto& dn = o.dayNight;
  c.dayNight.enabled = dn.enabled;
  c.dayNight.celestialMotionEnabled = dn.celestialMotionEnabled;
  c.dayNight.timeColorGradingEnabled = dn.timeColorGradingEnabled;
  c.dayNight.clockMode = wl::ClockMode(uint8_t(dn.clockMode));
  c.dayNight.renderTimeHours = dn.renderTimeHours;
  c.dayNight.customColorTemperatureProfile = dn.customColorTemperatureProfile;
  c.dayNight.midnightKelvin = dn.midnightKelvin;
  c.dayNight.dawnKelvin = dn.dawnKelvin;
  c.dayNight.noonKelvin = dn.noonKelvin;
  c.dayNight.duskKelvin = dn.duskKelvin;
  c.dayNight.affectAmbient = dn.affectAmbient;
  c.dayNight.dayAmbient = ToCore(dn.dayAmbient);
  c.dayNight.nightAmbient = ToCore(dn.nightAmbient);
  c.dayNight.dayTransitionStartDeg = dn.dayTransitionStartDeg;
  c.dayNight.dayTransitionEndDeg = dn.dayTransitionEndDeg;
  c.ambient.overrideEnabled = o.ambient.overrideEnabled;
  c.ambient.autoOverride = o.ambient.autoOverride;
  c.ambient.color = ToCore(o.ambient.color);
  const auto& st = o.sunStyle;
  c.sunStyle.realShadowLength = st.realShadowLength;
  c.sunStyle.noonAltitudeDeg = st.noonAltitudeDeg;
  c.sunStyle.customTint = st.customTint;
  c.sunStyle.pathSet = st.pathSet;
  c.sunStyle.pathNorth = st.pathNorth;
  for (size_t i = 0; i < st.tint.size(); ++i)
    c.sunStyle.tint[i] = {st.tint[i].r, st.tint[i].g, st.tint[i].b, st.tint[i].intensity};
}

void CompareResult(const dxvk::War3SunCycle::Result& a, const wl::SunCycle::Result& b, int scenario, int step) {
  Same(a.time01, b.time01, "time01", scenario, step);
  Same(a.renderTimeHours, b.renderTimeHours, "renderTimeHours", scenario, step);
  Same(a.realAltitudeRad, b.realAltitudeRad, "realAltitudeRad", scenario, step);
  Same(a.shadowAltRad, b.shadowAltRad, "shadowAltRad", scenario, step);
  Same(a.transitionRad, b.transitionRad, "transitionRad", scenario, step);
  Same(a.direction, b.direction, "direction", scenario, step);
  Same(a.color, b.color, "color", scenario, step);
  Same(a.shadowStrength, b.shadowStrength, "shadowStrength", scenario, step);
  Same(a.shadowTint, b.shadowTint, "shadowTint", scenario, step);
  Same(a.day, b.day, "day", scenario, step);
  Same(a.castAltitudeRad, b.castAltitudeRad, "castAltitudeRad", scenario, step);
  Same(a.lightDirection, b.lightDirection, "lightDirection", scenario, step);
  Same(a.lightElevationRad, b.lightElevationRad, "lightElevationRad", scenario, step);
  Same(a.dialX, b.dialX, "dialX", scenario, step);
  Same(a.dialY, b.dialY, "dialY", scenario, step);
}

std::vector<SettingsPair> SunScenarios() {
  std::vector<SettingsPair> out;
  auto add = [&](auto edit) {
    SettingsPair p = Pair();
    edit(p.original);
    Mirror(p);
    out.push_back(p);
  };
  add([](dxvk::War3RenderSettings&) {});
  add([](dxvk::War3RenderSettings& s) { s.sunStyle.realShadowLength = true; });
  add([](dxvk::War3RenderSettings& s) { s.sunStyle.realShadowLength = true; s.sunStyle.noonAltitudeDeg = 85.0f; });
  add([](dxvk::War3RenderSettings& s) { s.sunStyle.pathSet = true; s.sunStyle.pathNorth = 0.3f; });
  add([](dxvk::War3RenderSettings& s) {
    s.sunStyle.pathSet = true; s.sunStyle.pathNorth = 0.01f; s.sunStyle.realShadowLength = true; });
  add([](dxvk::War3RenderSettings& s) { s.sunStyle.pathSet = true; s.sunStyle.pathNorth = -0.9f; });
  add([](dxvk::War3RenderSettings& s) { s.sunStyle.customTint = true; s.sunStyle.tint[2].intensity = 2.5f; });
  add([](dxvk::War3RenderSettings& s) {
    s.dayNight.customColorTemperatureProfile = true; s.dayNight.dawnKelvin = 1800.0f; s.dayNight.noonKelvin = 7200.0f; });
  add([](dxvk::War3RenderSettings& s) { s.shadows.altitudeMode = dxvk::War3ShadowAltitudeMode::TimeLinear; });
  add([](dxvk::War3RenderSettings& s) {
    s.shadows.shadowLengthScale = 1.7f; s.shadows.shadowMaxLengthScale = 0.3f; s.shadows.nightShadowScale = 0.4f; });
  add([](dxvk::War3RenderSettings& s) { s.dayNight.timeColorGradingEnabled = false; s.sun.color = dxvk::Vector4(0.9f, 0.7f, 0.5f, 0.0f); });
  add([](dxvk::War3RenderSettings& s) {
    s.dayNight.celestialMotionEnabled = false; s.sun.direction = dxvk::Vector4(0.2f, -0.6f, -0.7f, 0.0f); });
  add([](dxvk::War3RenderSettings& s) { s.sunStyle.noonAltitudeDeg = std::nanf(""); s.sunStyle.pathNorth = std::nanf(""); });
  return out;
}

void TestSunEvaluate() {
  const auto scenarios = SunScenarios();
  for (size_t i = 0; i < scenarios.size(); ++i) {
    for (int step = -20; step <= 2020; ++step) {
      const float time01 = float(step) / 2000.0f;
      CompareResult(dxvk::War3SunCycle::Evaluate(scenarios[i].original, time01),
                    wl::SunCycle::Evaluate(scenarios[i].core, time01), int(i), step);
    }
    for (int deg = -95; deg <= 95; ++deg) {
      const float rad = float(deg) * 3.14159265f / 180.0f;
      Same(dxvk::War3SunCycle::GroundShare(rad), wl::SunCycle::GroundShare(rad), "GroundShare", int(i), deg);
      Same(dxvk::War3SunCycle::SunLight(float(deg), 0.3f), wl::SunCycle::SunLight(float(deg), 0.3f), "SunLight", int(i), deg);
      Same(dxvk::War3SunCycle::MoonLight(float(deg)), wl::SunCycle::MoonLight(float(deg)), "MoonLight", int(i), deg);
    }
    for (int h = 0; h <= 480; ++h) {
      const float hours = float(h) * 0.05f;
      Same(dxvk::War3SunCycle::TintAt(scenarios[i].original.sunStyle, hours),
           wl::SunCycle::TintAt(scenarios[i].core.sunStyle, hours), "TintAt", int(i), h);
      const float t01 = hours / 24.0f, factor = float(h % 11) / 10.0f;
      Same(dxvk::War3SunCycle::AmbientTint(scenarios[i].original.sunStyle, t01, factor),
           wl::SunCycle::AmbientTint(scenarios[i].core.sunStyle, t01, factor), "AmbientTint", int(i), h);
      Same(dxvk::War3SunCycle::AmbientBlend(scenarios[i].original.dayNight.nightAmbient,
                                             scenarios[i].original.dayNight.dayAmbient, factor),
           wl::SunCycle::AmbientBlend(scenarios[i].core.dayNight.nightAmbient,
                                      scenarios[i].core.dayNight.dayAmbient, factor), "AmbientBlend", int(i), h);
    }
    for (int k = 10; k <= 200; ++k)
      Same(dxvk::War3SunCycle::kelvinToRgb(float(k) * 100.0f), wl::SunCycle::KelvinToRgb(float(k) * 100.0f),
           "KelvinToRgb", int(i), k);
  }
}

void TestSunResolve() {
  auto scenarios = SunScenarios();
  scenarios[1].original.dayNight.clockMode = dxvk::War3LightingClockMode::Held;
  scenarios[1].original.dayNight.renderTimeHours = 17.25f;
  scenarios[2].original.shadows.lockSun = true;
  scenarios[2].original.shadows.lockSunTime = 0.31f;
  Mirror(scenarios[1]);
  Mirror(scenarios[2]);
  for (size_t i = 0; i < scenarios.size(); ++i) {
    dxvk::War3SunCycle original;
    wl::SunCycle core;
    const auto start = std::chrono::steady_clock::time_point(std::chrono::seconds(1000));
    for (int frame = 0; frame < 3000; ++frame) {
      // 16.7 ms frames; the game's clock in 100 ms steps, a jump at frame 1800,
      // unknown for the first 30 frames and around frame 2400.
      const auto now = start + std::chrono::microseconds(16700LL * frame);
      const int tick = (frame * 167) / 1000;
      float gameHours = 5.5f + float(tick) * 0.0147f;
      if (frame >= 1800)
        gameHours += 7.0f;
      gameHours = std::fmod(gameHours, 24.0f);
      if (frame < 30 || (frame >= 2400 && frame < 2420))
        gameHours = -1.0f;
      CompareResult(original.Resolve(&scenarios[i].original, gameHours, now),
                    core.Resolve(scenarios[i].core, gameHours, now), int(i), frame);
    }
  }
}

// ---- World lighting (independent expectations) ---------------------------

void TestWorldLighting() {
  wl::LightingSettings s;
  s.sun.direction = wl::Vec4(0.1f, -0.5f, -0.8f, 0.0f);
  s.sun.color = wl::Vec4(1.0f, 0.5f, 0.25f, 0.0f);
  s.sun.intensity = 2.0f;
  s.ambient.overrideEnabled = true;
  s.ambient.color = wl::Vec4(0.5f, 0.05f, 1.5f, 1.0f);
  wl::WorldLighting w = wl::ComposeWorldLighting(s, false);
  const bool ok = w.sunMode == 2u && w.sunColor[0] == 2.0f && w.sunColor[1] == 1.0f && w.sunColor[2] == 0.5f &&
      w.sunAmbient[0] == 0.5f && w.sunAmbient[1] == 0.2f && w.sunAmbient[2] == 1.5f && w.ambientOverride &&
      w.ambientColor == 0xFF7F0CFFu && w.materialAmbientWhite;
  ++g_checked;
  if (!ok) { std::printf("DIFF world lighting sunMode=%u ambient=%08X\n", w.sunMode, w.ambientColor); ++g_failures; }
  s.sun.enabled = false;
  ++g_checked;
  if (wl::ComposeWorldLighting(s, false).sunMode != 1u) { std::printf("DIFF disabled sun\n"); ++g_failures; }
  s.sun.enabled = true;
  s.sun.direction = wl::Vec4(0.0f, 0.0f, 0.2f, 0.0f);
  ++g_checked;
  if (wl::ComposeWorldLighting(s, true).sunMode != 1u) { std::printf("DIFF physical sky night\n"); ++g_failures; }
  s.sun.direction = wl::Vec4(0.0f);
  ++g_checked;
  if (wl::ComposeWorldLighting(s, false).sunMode != 0u) { std::printf("DIFF zero sun\n"); ++g_failures; }

  // The frame light: the sun's shading direction and colour feed light 0.
  wl::LightingSettings d;
  const wl::FrameLight noon = wl::ResolveFrameLight(d, 0.5f, false);
  ++g_checked;
  if (!(noon.world.sunMode == 2u && noon.world.sunDirection[2] < 0.0f && noon.settings.ambient.overrideEnabled &&
        std::memcmp(&noon.settings.sun.direction, &noon.sun.lightDirection, sizeof(wl::Vec4)) == 0)) {
    std::printf("DIFF frame light at noon\n");
    ++g_failures;
  }
}

// ---- Receiver uniform (independent expectations) --------------------------

void Expect(bool ok, const char* what) {
  ++g_checked;
  if (!ok) { std::printf("DIFF receiver %s\n", what); ++g_failures; }
}

void TestReceiver() {
  wl::CsmData csm;
  csm.cascadeCount = 2;
  csm.cascades[0].splitFar = 300.0f;
  csm.cascades[1].splitFar = 900.0f;
  csm.cascades[1].lightViewProj[3] = wl::Vec4(7.0f, 8.0f, 9.0f, 1.0f);
  wl::ReceiverFrame frame;
  frame.csm = &csm;
  frame.shadowResolution = 2048;
  frame.shadowStrength = 0.6f;
  frame.sunDirection = wl::Vec4(0.0f, 3.0f, -4.0f, 0.0f);
  frame.viewportWidth = 1600.0f;
  frame.viewportHeight = 900.0f;
  frame.shadowTint = wl::Vec4(1.2f, 9.0f, std::nanf(""), 0.0f);
  frame.viewProj[3] = wl::Vec4(1.0f, 2.0f, 3.0f, 1.0f);
  const wl::ReceiverUniform u = wl::PackReceiverUniform(frame, wl::ReceiverShadowSettings{}, wl::WorldPcss{});
  Expect(u.params.x == 0.6f && u.params.z == 1.0f / 2048.0f && u.params.w == 2.0f, "params");
  Expect(u.params2.x == 0.0004f * 2.0f && u.params2.w == 0.0f, "bias follows resolution");
  Expect(u.splitFar.x == 300.0f && u.splitFar.y == 900.0f && u.splitFar.z == 900.0f && u.splitFar.w == 900.0f,
         "splits pad with the last");
  Expect(std::memcmp(&u.lightViewProj[3], &csm.cascades[1].lightViewProj, sizeof(wl::Mat4)) == 0,
         "cascades pad with the last");
  Expect(u.sunDir.y == 0.6f && u.sunDir.z == -0.8f, "sun normalized");
  Expect(u.params3.z == 1.0f && u.params3.w == 12.0f && u.params4.x == 0.75f && u.params4.y == 16.0f &&
         u.params4.z == -std::tan(1.0f * 0.0174532925f) && u.params6.w == 0.0f, "world pcss");
  Expect(u.shadowTint.x == 1.2f && u.shadowTint.y == 4.0f && u.shadowTint.z == 1.0f, "tint shares");
  Expect(std::memcmp(&u.prevViewProj, &frame.viewProj, sizeof(wl::Mat4)) == 0 && u.taaParams.x == 0.0f,
         "no history: this frame's view-projection");
  Expect(u.pointRayParams.x == 0.0f && u.pointRayParams2.z == 0.0f, "no point rays");
  Expect(u.water.x == 24.0f && u.water.y == 72.0f && u.water.w == 0.0f, "water defaults");
  const wl::WorldPcss off = wl::WorldPcss::Validated(0.0f, 12.0f, 0.75f, 16.0f);
  const wl::ReceiverUniform texel = wl::PackReceiverUniform(frame, wl::ReceiverShadowSettings{}, off);
  Expect(texel.params3.w == 6.0f && texel.params4.z == 30.0f && texel.params6.w == 0.5f, "texel pcss model");
}

// ---- Casters ----------------------------------------------------------------
// The far-cascade alpha bias against WarVK's header; the depth biases against
// the expressions in d3d9_war3_shadow.cpp (DirectionalTerrainCasterDepthBias,
// the caster pipeline's casterClamp), which live inside that file.

void ExpectCaster(bool ok, const char* what) {
  ++g_checked;
  if (!ok) { std::printf("DIFF caster %s\n", what); ++g_failures; }
}

bool SameBits(float a, float b) { return std::memcmp(&a, &b, sizeof(float)) == 0; }

void TestCaster() {
  const float biases[] = {-1.0f, std::nanf(""), 0.0f, 0.1f, 0.25f, 0.3333f, 1.0f, 2.0f};
  for (float bias : biases)
    for (uint32_t count = 0; count <= 5u; ++count)
      for (uint32_t cascade = 0; cascade <= 6u; ++cascade)
        ExpectCaster(SameBits(dxvk::war3::render::ShadowAlphaRefBiasForCascade(bias, cascade, count),
                              wl::CasterAlphaRefBias(bias, cascade, count)), "far alpha bias");
  for (uint32_t res : {1u, 512u, 1024u, 2048u, 4096u, 8192u, 0u})
    ExpectCaster(SameBits(wl::TerrainCasterDepthBias(res),
                          0.0008f * (4096.0f / float(std::max<uint32_t>(res, 1u)))), "terrain depth bias");
  const dxvk::War3ShadowSettings original;
  const wl::CasterShadowSettings defaults;
  ExpectCaster(defaults.casterDepthBias == original.casterDepthBias &&
               defaults.casterSlopeBias == original.casterSlopeBias &&
               defaults.casterBiasClamp == original.casterBiasClamp &&
               defaults.alphaShadowFarAlphaRefBias == original.alphaShadowFarAlphaRefBias &&
               defaults.alphaShadowHashed == original.alphaShadowHashed, "defaults");
  const wl::CasterDepthBias pipeline = wl::CasterPipelineDepthBias(defaults, 2048u);
  ExpectCaster(pipeline.enabled && pipeline.constant == 1.0f && pipeline.slope == 1.5f &&
               SameBits(pipeline.clamp, 0.001f * (4096.0f / 2048.0f)), "pipeline bias");
  wl::CasterShadowSettings off;
  off.casterDepthBias = -1.0f;
  off.casterSlopeBias = 0.0f;
  ExpectCaster(!wl::CasterPipelineDepthBias(off, 4096u).enabled, "bias off");

  wl::CsmData csm;
  csm.cascadeCount = 3;
  csm.cascades[2].lightViewProj[3] = wl::Vec4(4.0f, 5.0f, 6.0f, 1.0f);
  wl::CasterDraw terrain;
  terrain.terrain = true;
  const wl::CasterPush t = wl::PackCasterPush(csm, 2, 2048u, terrain);
  ExpectCaster(t.flags == wl::kCasterFlagTerrain && SameBits(t.terrainDepthBias, 0.0016f) && t.alphaRef == 0.0f &&
               std::memcmp(&t.lightViewProj, &csm.cascades[2].lightViewProj, sizeof(wl::Mat4)) == 0, "terrain push");
  wl::CasterDraw leaf;
  leaf.alphaTested = true;
  leaf.alphaRef = 0.75f;
  wl::CasterShadowSettings options;
  options.alphaShadowFarAlphaRefBias = 0.5f;
  options.alphaShadowHashed = true;
  const wl::CasterPush l = wl::PackCasterPush(csm, 2, 4096u, leaf, options);
  ExpectCaster(l.flags == (wl::kCasterFlagAlphaTest | wl::kCasterFlagHashAlpha) && l.alphaRef == 1.0f &&
               l.terrainDepthBias == 0.0f, "alpha push clamps");
  const wl::CasterPush first = wl::PackCasterPush(csm, 0, 4096u, leaf, options);
  ExpectCaster(first.alphaRef == 0.75f, "first cascade keeps the reference");
}

// --- point lights: War3LightManager, the light block, the cube plan ---

struct PointRng {
  uint64_t state;
  explicit PointRng(uint64_t seed) : state(seed * 6364136223846793005ull + 1442695040888963407ull) {}
  uint32_t Next() {
    state = state * 6364136223846793005ull + 1442695040888963407ull;
    return uint32_t(state >> 33);
  }
  float Uniform(float lo, float hi) { return lo + (hi - lo) * float(Next() & 0xffffffu) / float(0xffffff); }
  bool Chance(uint32_t percent) { return Next() % 100u < percent; }
};

void ExpectPoint(bool ok, const char* what, int scenario) {
  ++g_checked;
  if (!ok) {
    if (g_failures < 40)
      std::printf("DIFF point %s scenario=%d\n", what, scenario);
    ++g_failures;
  }
}

template <typename A, typename B>
bool SameBytes(const A& a, const B& b) {
  static_assert(sizeof(A) == sizeof(B), "compared fields differ in size");
  return std::memcmp(&a, &b, sizeof(A)) == 0;
}

void TestPointDefaults() {
  const dxvk::War3ShadowSettings o;
  const wl::PointShadowSettings c;
  ExpectPoint(c.pointLightsEnabled == o.pointLightsEnabled && c.pointShadowEnabled == o.pointShadowEnabled &&
              c.pointShadowMaxLights == o.pointShadowMaxLights &&
              c.pointShadowResolution == o.pointShadowResolution && SameBits(c.pointShadowBias, o.pointShadowBias) &&
              SameBits(c.pointShadowPcfRadiusNear, o.pointShadowPcfRadiusNear) &&
              SameBits(c.pointShadowPcfRadiusFar, o.pointShadowPcfRadiusFar) &&
              SameBits(c.pointShadowTexelBiasScale, o.pointShadowTexelBiasScale) &&
              SameBits(c.pointShadowRangeFadeStart, o.pointShadowRangeFadeStart) &&
              SameBits(c.pointShadowCasterCullPadding, o.pointShadowCasterCullPadding) &&
              c.pointShadowFaceCulling == o.pointShadowFaceCulling &&
              c.pointShadowDebugLightIndex == o.pointShadowDebugLightIndex && !o.pointRayShadowEnabled &&
              o.pointShadowMaxCastersPerFace == 0u && o.pointShadowMaxFacesPerFrame == 6u &&
              !o.pointShadowTemporalReuse,
              "defaults", 0);
}

void RunPointScenario(int scenario, PointRng& rng, long& shadowPlans, long& faceLists) {
  auto& manager = dxvk::War3LightManager::Instance();
  manager.ClearLights();
  const uint32_t lightCount = 1u + rng.Next() % 16u;
  std::vector<wl::PointLight> core;
  for (uint32_t i = 0; i < lightCount; ++i) {
    const float x = rng.Uniform(-4000.0f, 4000.0f), y = rng.Uniform(-4000.0f, 4000.0f);
    const float z = rng.Chance(3) ? std::nanf("") : rng.Uniform(-200.0f, 900.0f);
    const float range = rng.Chance(10) ? rng.Uniform(0.0f, 1.5f) : rng.Uniform(50.0f, 3000.0f);
    const float r = rng.Chance(10) ? 0.0f : rng.Uniform(0.0f, 1.0f);
    const float g = rng.Chance(10) ? 0.0f : rng.Uniform(0.0f, 1.0f);
    const float b = rng.Chance(10) ? 0.0f : rng.Uniform(0.0f, 1.0f);
    const float intensity = rng.Chance(8) ? 0.0f : rng.Uniform(0.0f, 6.0f);
    const float shadow = rng.Chance(40) ? 0.0f : (rng.Chance(50) ? 1.0f : rng.Uniform(0.0f, 1.0f));
    const int32_t id = manager.AddPointLight(x, y, z, range, r, g, b, intensity, shadow);
    const bool active = !rng.Chance(12);
    if (!active)
      manager.SetPointLightActive(id, false);
    wl::PointLight light;
    light.position = wl::Vec4(x, y, z, std::max(1.0f, range));
    light.color = wl::Vec4(std::max(0.0f, r), std::max(0.0f, g), std::max(0.0f, b), std::max(0.0f, intensity));
    light.shadowIntensity = std::clamp(shadow, 0.0f, 1.0f);
    light.active = active;
    core.push_back(light);
  }
  const float cx = rng.Uniform(-5000.0f, 5000.0f), cy = rng.Uniform(-5000.0f, 5000.0f);
  const float cz = rng.Uniform(300.0f, 3000.0f);
  const dxvk::War3PointLightFrameSnapshot snapshot =
      manager.GetFrameSnapshot(uint64_t(scenario) + 1u, dxvk::Vector4(cx, cy, cz, 1.0f));
  const wl::PointLightList list = wl::RankPointLights(core.data(), uint32_t(core.size()), wl::Vec4(cx, cy, cz, 1.0f));

  bool sameList = list.count == snapshot.count && list.shadowCount == snapshot.shadowCount &&
      list.hasAny == snapshot.hasAny;
  for (uint32_t i = 0; sameList && i < list.count; ++i) {
    const dxvk::War3PointLight& o = snapshot.lights[i];
    sameList = SameBytes(list.lights[i].position, o.position) && SameBytes(list.lights[i].color, o.color) &&
        SameBits(list.lights[i].shadowIntensity, o.params.x);
  }
  ExpectPoint(sameList, "light list", scenario);

  // The light block: WarVK's freezePointUniform with the original matrix type.
  dxvk::Matrix4 view, proj;
  MakeCamera(cx * 0.5f, cy * 0.5f, 0.0f, rng.Uniform(-180.0f, 180.0f), rng.Uniform(20.0f, 80.0f),
             rng.Uniform(800.0f, 3000.0f), Lens{}, view, proj);
  wl::PointShadowSettings settings;
  settings.pointLightsEnabled = !rng.Chance(10);
  wl::PointLightUniform expected;
  std::memset(&expected, 0, sizeof(expected));
  if (settings.pointLightsEnabled && snapshot.hasAny) {
    expected.count = std::min<uint32_t>(snapshot.count, 16u);
    for (uint32_t i = 0; i < expected.count; ++i) {
      const dxvk::War3PointLight& source = snapshot.lights[i];
      const dxvk::Vector4 viewPosition = view * dxvk::Vector4(source.position.x, source.position.y,
                                                              source.position.z, 1.0f);
      expected.lights[i].position = ToCore(source.position);
      expected.lights[i].color = ToCore(source.color);
      expected.lights[i].params = wl::Vec4(source.params.x, viewPosition.x, viewPosition.y, viewPosition.z);
    }
  }
  const wl::PointLightUniform packed = wl::PackPointLightUniform(list, ToCore(view), settings);
  ExpectPoint(SameBytes(packed, expected), "light block", scenario);

  // The cube plan against War3BuildPointShadowCpuPlan.
  const uint32_t resolutions[] = {128u, 256u, 512u, 1024u, 2048u, 100u, 4096u};
  settings.pointShadowEnabled = !rng.Chance(10);
  settings.pointShadowResolution = resolutions[rng.Next() % 7u];
  settings.pointShadowMaxLights = rng.Next() % 6u;
  settings.pointShadowFaceCulling = !rng.Chance(20);
  settings.pointShadowCasterCullPadding = rng.Chance(20) ? rng.Uniform(0.5f, 2.0f) : 1.2f;

  dxvk::war3::render::War3PointShadowCpuPlanRequest request;
  request.generation = {1u, 1u, 1u, 1u};
  auto& payload = request.payload;
  payload.settings.pointLightsEnabled = settings.pointLightsEnabled;
  payload.settings.pointShadowEnabled = settings.pointShadowEnabled;
  payload.settings.pointShadowFaceCulling = settings.pointShadowFaceCulling;
  payload.settings.pointShadowResolution = settings.pointShadowResolution;
  payload.settings.pointShadowMaxLights = settings.pointShadowMaxLights;
  payload.settings.pointShadowMaxFacesPerFrame = 6u;
  payload.settings.pointShadowMaxCastersPerFace = 0u;
  payload.settings.pointShadowUpdatePeriod = 1u;
  payload.settings.pointShadowCasterCullPadding = settings.pointShadowCasterCullPadding;
  payload.seal = {1u, 1u, 1u};
  payload.hasAnyLight = snapshot.hasAny;
  payload.shadowLightCount = snapshot.shadowCount;
  for (uint32_t i = 0; i < std::min<uint32_t>(snapshot.shadowCount, 4u); ++i) {
    const dxvk::War3PointLight& l = snapshot.lights[i];
    payload.lights[i].position = {l.position.x, l.position.y, l.position.z, l.position.w};
    payload.lights[i].shadowIntensity = l.params.x;
    payload.lights[i].id = l.id;
  }
  struct Sphere { wl::Vec4 center; float radius; };
  std::vector<Sphere> spheres;
  const uint32_t casterCount = 1u + rng.Next() % 60u;
  for (uint32_t i = 0; i < casterCount; ++i) {
    dxvk::war3::render::War3PointShadowCpuCaster caster;
    const wl::PointLight* anchor = list.count ? &list.lights[rng.Next() % list.count] : nullptr;
    const float ox = anchor && std::isfinite(anchor->position.x) ? anchor->position.x : 0.0f;
    const float oy = anchor && std::isfinite(anchor->position.y) ? anchor->position.y : 0.0f;
    const float spread = rng.Uniform(10.0f, 4000.0f);
    caster.boundsCenter = {ox + rng.Uniform(-spread, spread), oy + rng.Uniform(-spread, spread),
                           rng.Uniform(-300.0f, 900.0f), 1.0f};
    caster.boundsRadius = rng.Chance(5) ? 0.0f : (rng.Chance(2) ? std::nanf("") : rng.Uniform(1.0f, 600.0f));
    caster.positionBufferIdentity = 1u;
    caster.positionBufferSize = 64u;
    caster.indexed = false;
    caster.frozenComplete = true;
    payload.storage.casters.push_back(caster);
    spheres.push_back({wl::Vec4(caster.boundsCenter.x, caster.boundsCenter.y, caster.boundsCenter.z, 1.0f),
                       caster.boundsRadius});
  }
  const auto result = dxvk::war3::render::War3BuildPointShadowCpuPlan(std::move(request));
  const wl::PointShadowPlan plan = wl::PlanPointShadows(list, settings);
  const bool rendered = result.disposition == dxvk::war3::render::War3PointShadowCpuPlanDisposition::Render;
  bool samePlan = rendered == (plan.lightCount > 0u);
  if (samePlan && rendered) {
    ++shadowPlans;
    samePlan = result.shadowLightCount == plan.lightCount && result.resolution == plan.resolution &&
        result.resourceCapacityLights == plan.capacityLights;
    for (uint32_t i = 0; samePlan && i < plan.lightCount; ++i) {
      const auto& o = result.lights[i];
      samePlan = SameBytes(o.lightPositionRange, plan.lights[i].lightPositionRange) &&
          SameBits(o.shadowIntensity, plan.lights[i].shadowIntensity) &&
          SameBytes(o.faceViewProjection, plan.lights[i].faceViewProj);
      for (uint32_t face = 0; samePlan && face < 6u; ++face) {
        std::vector<uint32_t> kept;
        for (uint32_t c = 0; c < spheres.size(); ++c) {
          if (wl::PointCasterInRange(spheres[c].center, spheres[c].radius, plan.lights[i].lightPositionRange,
                                     settings) &&
              wl::PointCasterOnFace(spheres[c].center, spheres[c].radius, plan.lights[i].lightPositionRange, face,
                                    settings))
            kept.push_back(c);
        }
        samePlan = kept == result.storage.faceCasters[i * 6u + face];
        ++faceLists;
      }
    }
  }
  ExpectPoint(samePlan, "cube plan", scenario);
}

void TestPointUniforms() {
  wl::PointShadowPlan plan;
  plan.lightCount = 2;
  plan.resolution = 1024;
  plan.lights[0].lightPositionRange = wl::Vec4(1.0f, 2.0f, 3.0f, 400.0f);
  plan.lights[0].shadowIntensity = 1.0f;
  plan.lights[1].lightPositionRange = wl::Vec4(4.0f, 5.0f, 6.0f, 50.0f);
  plan.lights[1].shadowIntensity = 0.5f;
  wl::PointShadowSettings s;
  wl::PointShadowUniform u = wl::PackPointShadowUniform(plan, s, 0x1u);
  ExpectPoint(u.lightCount == 2u && u.debugLightIndex == 0u && u.samplerIndex == 0u &&
              SameBytes(u.filterParams, wl::Vec4(0.65f, 1.15f, 0.50f, 0.78f)) &&
              SameBits(u.lights[0].bias, 0.05f) && u.lights[0].enabled == 1.0f &&
              u.lights[0].shadowIntensity == 1.0f && u.lights[1].enabled == 0.0f &&
              u.lights[1].shadowIntensity == 0.0f && u.lights[2].lightPos.w == 0.0f,
              "shadow block", 0);
  s.pointShadowBias = std::nanf("");
  s.pointShadowPcfRadiusNear = 9.0f;
  s.pointShadowPcfRadiusFar = std::nanf("");
  s.pointShadowTexelBiasScale = -1.0f;
  s.pointShadowRangeFadeStart = 2.0f;
  s.pointShadowDebugLightIndex = 9u;
  u = wl::PackPointShadowUniform(plan, s);
  ExpectPoint(SameBits(u.lights[1].bias, 0.05f) && u.lights[1].enabled == 1.0f && u.debugLightIndex == 3u &&
              SameBytes(u.filterParams, wl::Vec4(4.0f, 4.0f, 0.0f, 0.98f)),
              "shadow block fallbacks", 0);

  wl::CasterDraw leaf;
  leaf.alphaTested = true;
  leaf.alphaRef = 192.0f / 255.0f;
  leaf.terrain = true;
  plan.lights[1].faceViewProj[3][3] = wl::Vec4(7.0f, 8.0f, 9.0f, 1.0f);
  const wl::PointCasterPush pc = wl::PackPointCasterPush(plan, 1, 3, leaf);
  ExpectPoint(pc.flags == (wl::kCasterFlagPointLinearDepth | wl::kCasterFlagAlphaTest) &&
              pc.alphaRef == leaf.alphaRef && pc.terrainDepthBias == 0.0f && pc.resolution == 1024u &&
              SameBytes(pc.lightPositionRange, plan.lights[1].lightPositionRange) &&
              SameBytes(pc.faceViewProj, plan.lights[1].faceViewProj[3]),
              "caster push", 0);
}

void TestPointLights() {
  TestPointDefaults();
  TestPointUniforms();
  PointRng rng(20261130u);
  long shadowPlans = 0, faceLists = 0;
  for (int scenario = 0; scenario < 4000; ++scenario)
    RunPointScenario(scenario, rng, shadowPlans, faceLists);
  dxvk::War3LightManager::Instance().ClearLights();
  std::printf("point lights: 4000 scenarios, %ld cube plans, %ld face caster lists\n", shadowPlans, faceLists);
}

} // namespace

int main() {
  TestCsm();
  TestSunEvaluate();
  TestSunResolve();
  TestWorldLighting();
  TestReceiver();
  TestCaster();
  TestPointLights();
  std::printf("wlc equality: %ld checks, %d differences; csm frames %ld, oblique %ld, z0 moves %ld "
              "(oblique=%s dist=%s minDeg=%s)\n", g_checked, g_failures, g_csmFrames, g_obliqueFrames, g_z0Moves,
              std::getenv("WARVK_CSM_OBLIQUE") ? std::getenv("WARVK_CSM_OBLIQUE") : "default",
              std::getenv("WARVK_CSM_OBLIQUE_DIST") ? std::getenv("WARVK_CSM_OBLIQUE_DIST") : "default",
              std::getenv("WARVK_CSM_OBLIQUE_MIN_DEG") ? std::getenv("WARVK_CSM_OBLIQUE_MIN_DEG") : "default");
  return g_failures == 0 ? 0 : 1;
}
