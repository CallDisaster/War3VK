// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
//
// Contract vectors for Audastra's world.lighting provider (platform design
// §11.3): WarVK's own code gives the values the editor's provider must
// reproduce bit for bit. Batch 1:
//
// - sunCycle: WarVK's War3SunCycle::Evaluate (war3/effects/war3_sun_cycle.h)
//   at a time of day. The core's SunCycle is checked against it here as well;
//   any difference stops the run.
// - frameLight: one frame's light at a time of day, the core's
//   ResolveFrameLight with physicalSky=false (the editor's call). In WarVK the
//   same steps are inline in the settings resolver and the proxy frame
//   (SendWorldLighting / War3EffectiveLight0) and cannot be called alone.
// - groundProbe: the CSM ground probe's 5 x 3 grid in NDC at pixel centres,
//   as War3ShadowReceiverPass::recordGroundProbe picks the pixels.
// - groundMedian: pollGroundProbe's median of the valid heights.
//
// usage: wlc_contract_vectors <out.json> <generator commit>

#include "d3d9_war3_csm.h"
#include "war3/effects/war3_sun_cycle.h"

#include "../../wlc_sun.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace dxvk { Logger Logger::s_instance("wlc_contract_vectors.log"); }

namespace wl = war3_lighting;

namespace {

int g_failures = 0;

// ---- JSON ------------------------------------------------------------------

class Json {
public:
  std::string text;

  void Raw(const char* s) { text += s; }
  void Key(const char* k) { Comma(); text += '"'; text += k; text += "\":"; m_fresh = true; }
  void Open(char c) { Comma(); text += c; m_fresh = true; }
  void Close(char c) { text += c; m_fresh = false; }
  void Float(float v) {
    Comma();
    char buf[48];
    if (std::isnan(v)) std::snprintf(buf, sizeof(buf), "\"nan\"");
    else if (std::isinf(v)) std::snprintf(buf, sizeof(buf), v > 0 ? "\"inf\"" : "\"-inf\"");
    // -0 keeps its sign through JSON readers that turn "-0" into an integer.
    else if (v == 0.0f && std::signbit(v)) std::snprintf(buf, sizeof(buf), "-0.0");
    else std::snprintf(buf, sizeof(buf), "%.9g", double(v));
    text += buf;
    m_fresh = false;
  }
  void Uint(uint64_t v) { Comma(); text += std::to_string(v); m_fresh = false; }
  void Bool(bool v) { Comma(); text += v ? "true" : "false"; m_fresh = false; }
  void Str(const std::string& s) { Comma(); text += '"'; text += s; text += '"'; m_fresh = false; }
  void Null() { Comma(); text += "null"; m_fresh = false; }
  void Floats(const float* v, int n) { Open('['); for (int i = 0; i < n; ++i) Float(v[i]); Close(']'); }
  void Vec(const wl::Vec4& v) { const float f[4] = {v.x, v.y, v.z, v.w}; Floats(f, 4); }

  void KF(const char* k, float v) { Key(k); Float(v); }
  void KB(const char* k, bool v) { Key(k); Bool(v); }
  void KU(const char* k, uint64_t v) { Key(k); Uint(v); }
  void KV(const char* k, const wl::Vec4& v) { Key(k); Vec(v); }

private:
  bool m_fresh = true;
  void Comma() { if (!m_fresh) text += ','; m_fresh = false; }
};

void WriteSettings(Json& j, const wl::LightingSettings& s) {
  j.Open('{');
  j.Key("sun"); j.Open('{');
  j.KB("enabled", s.sun.enabled); j.KV("direction", s.sun.direction); j.KV("color", s.sun.color);
  j.KF("intensity", s.sun.intensity);
  j.Close('}');
  j.Key("shadows"); j.Open('{');
  j.KF("strength", s.shadows.strength); j.KU("altitudeMode", uint8_t(s.shadows.altitudeMode));
  j.KF("shadowLengthScale", s.shadows.shadowLengthScale);
  j.KF("shadowMaxLengthScale", s.shadows.shadowMaxLengthScale);
  j.KF("nightShadowScale", s.shadows.nightShadowScale);
  j.KB("lockSun", s.shadows.lockSun); j.KF("lockSunTime", s.shadows.lockSunTime);
  j.Close('}');
  const auto& d = s.dayNight;
  j.Key("dayNight"); j.Open('{');
  j.KB("enabled", d.enabled); j.KB("celestialMotionEnabled", d.celestialMotionEnabled);
  j.KB("timeColorGradingEnabled", d.timeColorGradingEnabled); j.KU("clockMode", uint8_t(d.clockMode));
  j.KF("renderTimeHours", d.renderTimeHours);
  j.KB("customColorTemperatureProfile", d.customColorTemperatureProfile);
  j.KF("midnightKelvin", d.midnightKelvin); j.KF("dawnKelvin", d.dawnKelvin);
  j.KF("noonKelvin", d.noonKelvin); j.KF("duskKelvin", d.duskKelvin);
  j.KB("affectAmbient", d.affectAmbient); j.KV("dayAmbient", d.dayAmbient); j.KV("nightAmbient", d.nightAmbient);
  j.KF("dayTransitionStartDeg", d.dayTransitionStartDeg); j.KF("dayTransitionEndDeg", d.dayTransitionEndDeg);
  j.Close('}');
  j.Key("ambient"); j.Open('{');
  j.KB("overrideEnabled", s.ambient.overrideEnabled); j.KB("autoOverride", s.ambient.autoOverride);
  j.KV("color", s.ambient.color);
  j.Close('}');
  const auto& st = s.sunStyle;
  j.Key("sunStyle"); j.Open('{');
  j.KB("realShadowLength", st.realShadowLength); j.KF("noonAltitudeDeg", st.noonAltitudeDeg);
  j.KB("customTint", st.customTint); j.KB("pathSet", st.pathSet); j.KF("pathNorth", st.pathNorth);
  j.Key("tint"); j.Open('[');
  for (const auto& t : st.tint) { const float f[4] = {t.r, t.g, t.b, t.intensity}; j.Floats(f, 4); }
  j.Close(']');
  j.Close('}');
  j.Close('}');
}

void WriteSun(Json& j, const wl::SunCycle::Result& r) {
  j.Open('{');
  j.KF("time01", r.time01); j.KF("renderTimeHours", r.renderTimeHours);
  j.KF("realAltitudeRad", r.realAltitudeRad); j.KF("shadowAltRad", r.shadowAltRad);
  j.KF("transitionRad", r.transitionRad); j.KV("direction", r.direction); j.KV("color", r.color);
  j.KF("shadowStrength", r.shadowStrength); j.KV("shadowTint", r.shadowTint); j.KB("day", r.day);
  j.KF("castAltitudeRad", r.castAltitudeRad); j.KV("lightDirection", r.lightDirection);
  j.KF("lightElevationRad", r.lightElevationRad); j.KF("dialX", r.dialX); j.KF("dialY", r.dialY);
  j.Close('}');
}

void WriteWorld(Json& j, const wl::WorldLighting& w) {
  j.Open('{');
  j.KU("sunMode", w.sunMode);
  j.Key("sunDirection"); j.Floats(w.sunDirection, 3);
  j.Key("sunColor"); j.Floats(w.sunColor, 3);
  j.Key("sunAmbient"); j.Floats(w.sunAmbient, 3);
  j.KB("ambientOverride", w.ambientOverride);
  char hex[16];
  std::snprintf(hex, sizeof(hex), "0x%08X", w.ambientColor);
  j.Key("ambientColor"); j.Str(hex);
  j.KB("materialAmbientWhite", w.materialAmbientWhite);
  j.Close('}');
}

// ---- WarVK's settings and the core's -------------------------------------

wl::Vec4 ToCore(const dxvk::Vector4& v) { return wl::Vec4(v.x, v.y, v.z, v.w); }

// The fields the sun reads, from WarVK's settings into the core's (the
// equality test's Mirror).
wl::LightingSettings Mirror(const dxvk::War3RenderSettings& o) {
  wl::LightingSettings c;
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
  return c;
}

struct Scenario {
  const char* name;
  dxvk::War3RenderSettings original;
};

std::vector<Scenario> Scenarios() {
  std::vector<Scenario> out;
  auto add = [&](const char* name, auto edit) {
    Scenario s{name, dxvk::War3RenderSettings()};
    edit(s.original);
    out.push_back(s);
  };
  add("defaults", [](dxvk::War3RenderSettings&) {});
  add("realShadowLength", [](dxvk::War3RenderSettings& s) { s.sunStyle.realShadowLength = true; });
  add("realShadowLength.noon85", [](dxvk::War3RenderSettings& s) {
    s.sunStyle.realShadowLength = true; s.sunStyle.noonAltitudeDeg = 85.0f; });
  add("path.north0.3", [](dxvk::War3RenderSettings& s) { s.sunStyle.pathSet = true; s.sunStyle.pathNorth = 0.3f; });
  add("path.north0.01.real", [](dxvk::War3RenderSettings& s) {
    s.sunStyle.pathSet = true; s.sunStyle.pathNorth = 0.01f; s.sunStyle.realShadowLength = true; });
  add("path.north-0.9", [](dxvk::War3RenderSettings& s) { s.sunStyle.pathSet = true; s.sunStyle.pathNorth = -0.9f; });
  add("customTint", [](dxvk::War3RenderSettings& s) { s.sunStyle.customTint = true; s.sunStyle.tint[2].intensity = 2.5f; });
  add("kelvinProfile", [](dxvk::War3RenderSettings& s) {
    s.dayNight.customColorTemperatureProfile = true; s.dayNight.dawnKelvin = 1800.0f; s.dayNight.noonKelvin = 7200.0f; });
  add("altitude.timeLinear", [](dxvk::War3RenderSettings& s) {
    s.shadows.altitudeMode = dxvk::War3ShadowAltitudeMode::TimeLinear; });
  add("shadowLengths", [](dxvk::War3RenderSettings& s) {
    s.shadows.shadowLengthScale = 1.7f; s.shadows.shadowMaxLengthScale = 0.3f; s.shadows.nightShadowScale = 0.4f; });
  add("grading.off.sunColor", [](dxvk::War3RenderSettings& s) {
    s.dayNight.timeColorGradingEnabled = false; s.sun.color = dxvk::Vector4(0.9f, 0.7f, 0.5f, 0.0f); });
  add("motion.off.sunDirection", [](dxvk::War3RenderSettings& s) {
    s.dayNight.celestialMotionEnabled = false; s.sun.direction = dxvk::Vector4(0.2f, -0.6f, -0.7f, 0.0f); });
  add("style.nan", [](dxvk::War3RenderSettings& s) {
    s.sunStyle.noonAltitudeDeg = std::nanf(""); s.sunStyle.pathNorth = std::nanf(""); });
  // The cases below exercise the world lighting's three sun modes and the
  // ambient paths.
  add("sun.disabled", [](dxvk::War3RenderSettings& s) { s.sun.enabled = false; });
  add("motion.off.sunZero", [](dxvk::War3RenderSettings& s) {
    s.dayNight.celestialMotionEnabled = false; s.sun.direction = dxvk::Vector4(0.0f, 0.0f, 0.0f, 0.0f); });
  add("motion.off.intensity2", [](dxvk::War3RenderSettings& s) {
    s.dayNight.celestialMotionEnabled = false; s.dayNight.timeColorGradingEnabled = false;
    s.sun.direction = dxvk::Vector4(0.1f, -0.5f, -0.8f, 0.0f); s.sun.color = dxvk::Vector4(1.0f, 0.5f, 0.25f, 0.0f);
    s.sun.intensity = 2.0f; });
  add("ambient.override", [](dxvk::War3RenderSettings& s) {
    s.dayNight.timeColorGradingEnabled = false; s.ambient.overrideEnabled = true;
    s.ambient.color = dxvk::Vector4(0.5f, 0.05f, 1.5f, 1.0f); });
  add("ambient.notAffected", [](dxvk::War3RenderSettings& s) { s.dayNight.affectAmbient = false; });
  add("dayNight.disabled", [](dxvk::War3RenderSettings& s) { s.dayNight.enabled = false; });
  return out;
}

std::vector<float> Hours() {
  std::vector<float> h;
  for (int i = 0; i <= 24; ++i)
    h.push_back(float(i));
  for (float x : {5.5f, 6.5f, 17.5f, 18.5f, 5.75f, 6.25f, 17.9f, 18.1f, 23.99f})
    h.push_back(x);
  std::sort(h.begin(), h.end());
  return h;
}

// The editor's time01 (WarVKLightingPreview.cpp ResolveWarVKPreviewLight):
// 24:00 is 00:00.
float Time01(float hours) { return (hours >= 24.0f ? 0.0f : hours) / 24.0f; }

bool SameBytes(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n) == 0; }

bool SameSun(const dxvk::War3SunCycle::Result& a, const wl::SunCycle::Result& b) {
#define S(f) SameBytes(&a.f, &b.f, sizeof(b.f))
  return S(time01) && S(renderTimeHours) && S(realAltitudeRad) && S(shadowAltRad) && S(transitionRad) &&
      S(direction) && S(color) && S(shadowStrength) && S(shadowTint) && S(day) && S(castAltitudeRad) &&
      S(lightDirection) && S(lightElevationRad) && S(dialX) && S(dialY);
#undef S
}

wl::SunCycle::Result ToCoreResult(const dxvk::War3SunCycle::Result& a) {
  wl::SunCycle::Result r;
  r.time01 = a.time01; r.renderTimeHours = a.renderTimeHours; r.realAltitudeRad = a.realAltitudeRad;
  r.shadowAltRad = a.shadowAltRad; r.transitionRad = a.transitionRad; r.direction = ToCore(a.direction);
  r.color = ToCore(a.color); r.shadowStrength = a.shadowStrength; r.shadowTint = ToCore(a.shadowTint);
  r.day = a.day; r.castAltitudeRad = a.castAltitudeRad; r.lightDirection = ToCore(a.lightDirection);
  r.lightElevationRad = a.lightElevationRad; r.dialX = a.dialX; r.dialY = a.dialY;
  return r;
}

void WriteSunCycle(Json& j, const std::vector<Scenario>& scenarios, const std::vector<float>& hours) {
  j.Key("sunCycle"); j.Open('[');
  for (const Scenario& s : scenarios) {
    const wl::LightingSettings core = Mirror(s.original);
    j.Open('{');
    j.Key("name"); j.Str(s.name);
    j.Key("settings"); WriteSettings(j, core);
    j.Key("samples"); j.Open('[');
    for (float h : hours) {
      const float t = Time01(h);
      const auto original = dxvk::War3SunCycle::Evaluate(s.original, t);
      if (!SameSun(original, wl::SunCycle::Evaluate(core, t))) {
        std::printf("DIFF sun cycle %s hours=%g: the core no longer matches WarVK\n", s.name, double(h));
        ++g_failures;
      }
      j.Open('{');
      j.KF("hours", h); j.KF("time01", t);
      j.Key("result"); WriteSun(j, ToCoreResult(original));
      j.Close('}');
    }
    j.Close(']');
    j.Close('}');
  }
  j.Close(']');
}

void WriteFrameLight(Json& j, const std::vector<Scenario>& scenarios, const std::vector<float>& hours) {
  j.Key("frameLight"); j.Open('[');
  for (const Scenario& s : scenarios) {
    const wl::LightingSettings core = Mirror(s.original);
    j.Open('{');
    j.Key("name"); j.Str(s.name);
    j.KB("physicalSky", false);
    j.Key("settings"); WriteSettings(j, core);
    j.Key("samples"); j.Open('[');
    for (float h : hours) {
      const float t = Time01(h);
      const wl::FrameLight f = wl::ResolveFrameLight(core, t, false);
      j.Open('{');
      j.KF("hours", h); j.KF("time01", t);
      j.Key("sun"); WriteSun(j, f.sun);
      // ResolveFrameLight writes the hour's ambient, the sun and the render
      // hour back into the settings; the rest is the input unchanged.
      j.Key("settingsAfter"); j.Open('{');
      j.Key("sun"); j.Open('{');
      j.KB("enabled", f.settings.sun.enabled); j.KV("direction", f.settings.sun.direction);
      j.KV("color", f.settings.sun.color); j.KF("intensity", f.settings.sun.intensity);
      j.Close('}');
      j.Key("dayNight"); j.Open('{');
      j.KF("renderTimeHours", f.settings.dayNight.renderTimeHours);
      j.Close('}');
      j.Key("ambient"); j.Open('{');
      j.KB("overrideEnabled", f.settings.ambient.overrideEnabled);
      j.KB("autoOverride", f.settings.ambient.autoOverride); j.KV("color", f.settings.ambient.color);
      j.Close('}');
      j.Close('}');
      j.Key("world"); WriteWorld(j, f.world);
      j.Close('}');
    }
    j.Close(']');
    j.Close('}');
  }
  j.Close(']');
}

// ---- Ground probe ------------------------------------------------------------

// War3ShadowReceiverPass::recordGroundProbe's pixel choice
// (d3d9_war3_shadow_resources.cpp), for a viewport and its depth extent.
void ProbeNdc(float vx, float vy, float vw, float vh, uint32_t ew, uint32_t eh, float out[30]) {
  static constexpr float kFx[5] = {0.30f, 0.40f, 0.50f, 0.60f, 0.70f};
  static constexpr float kFy[3] = {0.40f, 0.50f, 0.60f};
  uint32_t n = 0u;
  for (float fy : kFy) {
    for (float fx : kFx) {
      const float px = vx + fx * vw;
      const float py = vy + fy * vh;
      const int32_t ix = std::clamp(int32_t(px), 0, int32_t(ew) - 1);
      const int32_t iy = std::clamp(int32_t(py), 0, int32_t(eh) - 1);
      out[2u * n + 0u] = (float(ix) + 0.5f - vx) / vw * 2.0f - 1.0f;
      out[2u * n + 1u] = 1.0f - (float(iy) + 0.5f - vy) / vh * 2.0f;
      ++n;
    }
  }
}

void WriteGroundProbe(Json& j) {
  struct Vp { float x, y, w, h; };
  const Vp viewports[] = {{0, 0, 1920, 1080}, {0, 0, 1422, 1033}, {0, 0, 1280, 720}, {0, 0, 1024, 768},
                          {0, 0, 800, 600}, {0, 0, 1919, 1079}, {0, 0, 2560, 1440}, {0, 0, 3840, 2160}};
  j.Key("groundProbe"); j.Open('[');
  for (const Vp& v : viewports) {
    float ndc[30];
    ProbeNdc(v.x, v.y, v.w, v.h, uint32_t(v.w), uint32_t(v.h), ndc);
    j.Open('{');
    j.Key("viewport"); const float vp[4] = {v.x, v.y, v.w, v.h}; j.Floats(vp, 4);
    j.Key("ndc"); j.Open('[');
    for (int i = 0; i < 15; ++i) j.Floats(ndc + 2 * i, 2);
    j.Close(']');
    j.Close('}');
  }
  j.Close(']');
}

// pollGroundProbe's median: the samples that carry ground (in the editor, the
// rays that hit the terrain), at least 5, nth_element at valid / 2.
bool GroundMedian(const std::vector<float>& samples, float& out) {
  std::array<float, 15> heights = {};
  uint32_t valid = 0u;
  for (float z : samples)
    if (std::isfinite(z) && valid < heights.size())
      heights[valid++] = z;
  if (valid < 5u)
    return false;
  std::nth_element(heights.begin(), heights.begin() + valid / 2u, heights.begin() + valid);
  out = heights[valid / 2u];
  return true;
}

void WriteGroundMedian(Json& j) {
  const float nan = std::nanf("");
  const std::vector<std::vector<float>> cases = {
      {12, 40, 8, 33, 33, 70, 5, 19, 21, 22, 23, 1, 90, 64, 2},
      {100, 100, 100, 100, 100},
      {7, 3, 9, 1},
      {6, 1, 5, 2, 4, 3},
      {nan, 10, nan, 30, 20, 50, 40, nan},
      {nan, nan, nan, nan, 1, 2, 3, 4},
      // No +0/-0 ties: they compare equal, and two nth_element implementations
      // may return either.
      {-80.5f, -12.25f, 0.0f, 3.5f, 1200.0f, -3000.0f, -0.5f},
      {256, 256, 255.999f, 256.001f, 256, 512, 0, 128, 384, 256, 256, 256, 256, 256, 256},
      {},
  };
  j.Key("groundMedian"); j.Open('[');
  for (const auto& c : cases) {
    j.Open('{');
    j.Key("samples"); j.Open('[');
    for (float z : c) { if (std::isfinite(z)) j.Float(z); else j.Null(); }
    j.Close(']');
    float m = 0.0f;
    j.Key("median");
    if (GroundMedian(c, m)) j.Float(m); else j.Null();
    j.Close('}');
  }
  j.Close(']');
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: wlc_contract_vectors <out.json> <generator commit>\n");
    return 2;
  }
  const auto scenarios = Scenarios();
  const auto hours = Hours();
  Json j;
  j.Open('{');
  j.Key("schema"); j.Str("warvk-world-lighting-contract/1");
  j.Key("batch"); j.Uint(1);
  j.Key("generator"); j.Open('{');
  j.Key("repository"); j.Str("WarVK (War3MapReforge Core/Base/Graphics/dxvk)");
  j.Key("file"); j.Str("src/war3_lighting_core/tests/contract/wlc_contract_vectors.cpp");
  j.Key("commit"); j.Str(argv[2]);
  j.Close('}');
  WriteSunCycle(j, scenarios, hours);
  WriteFrameLight(j, scenarios, hours);
  WriteGroundProbe(j);
  WriteGroundMedian(j);
  j.Close('}');
  j.text += '\n';
  if (g_failures != 0) {
    std::printf("wlc contract vectors: %d differences, nothing written\n", g_failures);
    return 1;
  }
  FILE* f = std::fopen(argv[1], "wb");
  if (!f) { std::printf("cannot write %s\n", argv[1]); return 1; }
  std::fwrite(j.text.data(), 1, j.text.size(), f);
  std::fclose(f);
  std::printf("wlc contract vectors: %zu scenarios x %zu times, %zu bytes -> %s\n", scenarios.size(), hours.size(),
              j.text.size(), argv[1]);
  return 0;
}
