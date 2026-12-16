// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
//
// world.lighting contract vectors, batch 2: the semantics of the lighting
// commands the editor's provider turns into its inputs. WarVK's own command
// processor (war3/japi/war3_japi_v1.cpp, normal build, x86 like the game
// side) runs each command sequence; the vectors record every reply and the
// lighting state afterwards.
//
// Linked with WarVK's settings types and War3LightManager (header). The
// settings mailbox becomes one plain War3RenderSettings; the point-light
// entry points of war3_shader_api.cpp are copied below unchanged. Every
// other outside function the processor references is left unresolved: the
// lighting commands never reach them, and a call would crash the run.
//
// Public ids are never reused within a process, so every sequence runs in a
// process of its own (build_command_vectors.py).
//
// usage: warvk_command_vectors --count
//        warvk_command_vectors --initial
//        warvk_command_vectors <sequence index>

#include "war3/japi/war3_japi_v1.h"
#include "d3d9_war3_light.h"
#include "d3d9_war3_settings.h"
#include "war3/war3.h"
#ifndef WAR3_SHADER_API_INTERNAL
#define WAR3_SHADER_API_INTERNAL 1
#endif
#include "war3_shader_api.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

// ---- The settings mailbox: one plain copy ------------------------------------

namespace {
dxvk::War3RenderSettings g_settings;
}

namespace dxvk::war3 {

struct War3SettingsWrite::Impl {
  War3RenderSettings* settings = nullptr;
};

War3SettingsWrite::War3SettingsWrite() noexcept = default;
War3SettingsWrite::War3SettingsWrite(War3SettingsWrite&& other) noexcept = default;
War3SettingsWrite& War3SettingsWrite::operator=(War3SettingsWrite&& other) noexcept = default;
War3SettingsWrite::~War3SettingsWrite() = default;
War3SettingsWrite::operator bool() const noexcept { return m_impl && m_impl->settings; }
bool War3SettingsWrite::operator==(std::nullptr_t) const noexcept { return !static_cast<bool>(*this); }
bool War3SettingsWrite::operator!=(std::nullptr_t) const noexcept { return static_cast<bool>(*this); }
War3RenderSettings* War3SettingsWrite::get() const noexcept { return m_impl ? m_impl->settings : nullptr; }
War3RenderSettings* War3SettingsWrite::operator->() const noexcept { return get(); }
War3RenderSettings& War3SettingsWrite::operator*() const noexcept { return *get(); }

War3SettingsWrite GetMutableSettings() {
  War3SettingsWrite write;
  write.m_impl = std::make_unique<War3SettingsWrite::Impl>();
  write.m_impl->settings = &g_settings;
  return write;
}

bool HasActivePipeline() { return true; }

namespace game {
bool IsUnitWalkHookAvailable() { return false; }
}

} // namespace dxvk::war3

// ---- war3_shader_api.cpp's point-light entry points, unchanged ---------------

namespace war3shader {
using dxvk::war3::GetMutableSettings;

WAR3_SHADER_API int32_t AddPointLight(
    float x, float y, float z,
    float range,
    float r, float g, float b,
    float intensity,
    float shadowIntensity) {
    const int32_t id = dxvk::War3LightManager::Instance().AddPointLight(
        x, y, z, range, r, g, b, intensity, shadowIntensity);
    if (id != 0) {
        if (auto settings = GetMutableSettings()) {
            settings->shadows.pointLightsEnabled = true;
            if (shadowIntensity > 0.0f)
                settings->shadows.pointShadowEnabled = true;
        }
    }
    return id;
}

WAR3_SHADER_API bool SetPointLightShadowIntensity(int32_t id,
                                                  float shadowIntensity) {
    const bool ok = dxvk::War3LightManager::Instance().SetPointLightShadowIntensity(
        id, shadowIntensity);
    if (ok && shadowIntensity > 0.0f) {
        if (auto settings = GetMutableSettings()) {
            settings->shadows.pointLightsEnabled = true;
            settings->shadows.pointShadowEnabled = true;
        }
    }
    return ok;
}

WAR3_SHADER_API bool RemovePointLight(int32_t id) {
    return dxvk::War3LightManager::Instance().RemovePointLight(id);
}

} // namespace war3shader

// ---- Vectors -------------------------------------------------------------------

namespace {

namespace japi = dxvk::war3::japi;

struct Sequence {
  const char* name;
  std::vector<std::string> commands;
};

std::string Cmd(const char* body) { return std::string("warvk:v1;") + body; }

std::vector<Sequence> Corpus() {
  std::vector<Sequence> c;
  auto add = [&](const char* name, std::vector<std::string> commands) { c.push_back({name, std::move(commands)}); };

  // The wire format, on commands whose effect is easy to see.
  add("parse.real", {
      Cmd("csm.setLayout;i:2;r:1000"), Cmd("csm.setLayout;i:2;r:1e3"), Cmd("csm.setLayout;i:2;r:1E3"),
      Cmd("csm.setLayout;i:2;r:.5"), Cmd("csm.setLayout;i:2;r:2000."), Cmd("csm.setLayout;i:2;r:+3000"),
      Cmd("csm.setLayout;i:2;r:0x400"), Cmd("csm.setLayout;i:2;r:0x1p10"), Cmd("csm.setLayout;i:2;r:nan"),
      Cmd("csm.setLayout;i:2;r:inf"), Cmd("csm.setLayout;i:2;r:-inf"), Cmd("csm.setLayout;i:2;r:1e39"),
      Cmd("csm.setLayout;i:2;r:4096.000000000001"), Cmd("csm.setLayout;i:2;r: 5000"), Cmd("csm.setLayout;i:2;r:5000 "),
      Cmd("csm.setLayout;i:2;r:"), Cmd("csm.setLayout;i:2;r:1,5"), Cmd("csm.setLayout;i:2;r:6000;"),
      Cmd("csm.setLayout;i:2;r:007000"), Cmd("csm.setLayout;i:2;7000"), Cmd("csm.setLayout;i:2;i:7000"),
      Cmd("csm.setLayout;i:2;r:-0"), Cmd("csm.setLayout;i:3;r:2500.25")});
  add("parse.integer", {
      Cmd("csm.setLayout;i:3;r:3000"), Cmd("csm.setLayout;i:+2;r:3000"), Cmd("csm.setLayout;i:02;r:3000"),
      Cmd("csm.setLayout;i:-0;r:3000"), Cmd("csm.setLayout;i:2.0;r:3000"), Cmd("csm.setLayout;i:2147483647;r:3000"),
      Cmd("csm.setLayout;i:2147483648;r:3000"), Cmd("csm.setLayout;i:-2147483649;r:3000"),
      Cmd("csm.setLayout;i:0x2;r:3000"), Cmd("csm.setLayout;i:;r:3000"), Cmd("csm.setLayout;i:1;r:3000")});
  add("parse.boolean", {
      Cmd("sun.setEnabled;b:0"), Cmd("sun.setEnabled;b:1"), Cmd("sun.setEnabled;b:true"), Cmd("sun.setEnabled;b:2"),
      Cmd("sun.setEnabled;b:"), Cmd("sun.setEnabled;b:00"), Cmd("sun.setEnabled;i:0"), Cmd("sun.setEnabled;b:0")});
  add("parse.envelope", {
      "warvk:sun.setEnabled;b:1", "warvk:v2;sun.setEnabled;b:1", "warvk:v1", "warvk:v1;", Cmd("sun.setenabled;b:1"),
      Cmd("sun.setEnabled"), Cmd("sun.setEnabled;b:1;b:1"), Cmd("sun.unknown;b:1"), Cmd(";sun.setEnabled;b:1"),
      Cmd("sun.setEnabled;;b:1"), Cmd("sun.setEnabled;b:1\t"), Cmd("sun.setEnabled;b:\xc3\xa9"),
      Cmd(("sun.setDirection;r:1;r:1;r:" + std::string(500, '1')).c_str()),
      Cmd("lightingCycle.setColorTemperatureProfile;r:1;r:1;r:1;r:1;r:1;r:1;r:1;r:1;r:1;r:1;r:1;r:1;r:1;r:1;r:1;r:1;r:1"),
      Cmd("sun.setEnabled;b:0")});
  add("parse.id", {
      Cmd("pointLight.create;r:0;r:0;r:100;r:500;r:1;r:1;r:1;r:1"), Cmd("pointLight.setRadius;d:1;r:600"),
      Cmd("pointLight.setRadius;d:0;r:600"), Cmd("pointLight.setRadius;d:-1;r:600"), Cmd("pointLight.setRadius;d:01;r:700"),
      Cmd("pointLight.setRadius;d:+1;r:700"), Cmd("pointLight.setRadius;d:x;r:700"), Cmd("pointLight.setRadius;i:1;r:700"),
      Cmd("pointLight.setRadius;d:2;r:700"), Cmd("pointLight.setRadius;d:4294967297;r:700")});

  add("sun", {
      Cmd("sun.setDirection;r:0.3;r:-0.5;r:-0.8"), Cmd("sun.setDirection;r:0;r:0;r:0"),
      Cmd("sun.setDirection;r:0.00005;r:0;r:0"), Cmd("sun.setDirection;r:0.0002;r:0;r:0"),
      Cmd("sun.setDirection;r:-120;r:40;r:-300"), Cmd("sun.setDirection;r:1e30;r:1e30;r:1e30"),
      Cmd("sun.setDirection;r:0.1;r:0.2;r:0.97"), Cmd("sun.setColorIntensity;r:1;r:0.9;r:0.8;r:1.2"),
      Cmd("sun.setColorIntensity;r:-0.1;r:0.9;r:0.8;r:1"), Cmd("sun.setColorIntensity;r:1;r:1;r:1;r:-1"),
      Cmd("sun.setColorIntensity;r:20;r:0;r:7.5;r:0"), Cmd("sun.setEnabled;b:0"), Cmd("sun.setEnabled;b:1")});
  add("csm", {
      Cmd("csm.setEnabled;b:0"), Cmd("csm.setLayout;i:0;r:3000"), Cmd("csm.setLayout;i:5;r:3000"),
      Cmd("csm.setLayout;i:1;r:255.9"), Cmd("csm.setLayout;i:1;r:256"), Cmd("csm.setLayout;i:4;r:50000"),
      Cmd("csm.setLayout;i:4;r:50000.01"), Cmd("csm.setTuning;r:-0.0001;r:10"), Cmd("csm.setTuning;r:1.0001;r:10"),
      Cmd("csm.setTuning;r:0.0004;r:10000.5"), Cmd("csm.setTuning;r:1;r:10000"), Cmd("csm.setTuning;r:0.0004;r:250"),
      Cmd("csm.setEnabled;b:1")});
  add("clock", {
      Cmd("dayNight.setTime;r:-0.1"), Cmd("dayNight.setTime;r:12.5"), Cmd("dayNight.setTime;r:24"),
      Cmd("dayNight.setTime;r:24.01"), Cmd("lightingClock.setMode;i:3"), Cmd("lightingClock.setMode;i:-1"),
      Cmd("lightingClock.setMode;i:0"), Cmd("lightingClock.holdTime;r:6.75"), Cmd("lightingClock.setMode;i:2"),
      Cmd("lightingClock.setDayDuration;r:0.99"), Cmd("lightingClock.setDayDuration;r:1"),
      Cmd("lightingClock.setDayDuration;r:86400"), Cmd("lightingClock.setDayDuration;r:86400.5"),
      Cmd("lightingClock.setDayDuration;r:600")});
  add("clock.speed", {
      Cmd("dayNight.setSpeed;r:-1"), Cmd("dayNight.setSpeed;r:480.01"), Cmd("dayNight.setSpeed;r:2"),
      Cmd("dayNight.setSpeed;r:0.0001"), Cmd("dayNight.setSpeed;r:480"), Cmd("dayNight.setSpeed;r:0.3"),
      Cmd("dayNight.setSpeed;r:0")});
  add("cycle", {
      Cmd("dayNight.setEnabled;b:0"), Cmd("lightingCycle.setCelestialMotionEnabled;b:1"),
      Cmd("lightingCycle.setTimeColorGradingEnabled;b:1"), Cmd("lightingCycle.setTimeColorGradingEnabled;b:0"),
      Cmd("lightingCycle.setColorTemperatureProfile;r:999;r:2500;r:6500;r:2500"),
      Cmd("lightingCycle.setColorTemperatureProfile;r:9000;r:2500;r:6500;r:20001"),
      Cmd("lightingCycle.setColorTemperatureProfile;r:1000;r:1800;r:7200;r:20000"),
      Cmd("lightingCycle.resetColorTemperatureProfile"),
      Cmd("lightingCycle.setColorTemperatureProfile;r:12000;r:2200;r:5600;r:3100"), Cmd("dayNight.setEnabled;b:1"),
      Cmd("lightingCycle.setCelestialMotionEnabled;b:0")});

  add("pointLight.lifecycle", {
      Cmd("pointLight.create;r:100;r:200;r:50;r:0;r:1;r:1;r:1;r:1"),
      Cmd("pointLight.create;r:100;r:200;r:50;r:-5;r:1;r:1;r:1;r:1"),
      Cmd("pointLight.create;r:100;r:200;r:50;r:0.5;r:1;r:0.5;r:0.25;r:2"),
      Cmd("pointLight.create;r:-300;r:0;r:0;r:800;r:-1;r:0;r:0;r:1"),
      Cmd("pointLight.create;r:-300;r:0;r:0;r:800;r:1;r:0;r:0;r:-1"),
      Cmd("pointLight.create;r:-300;r:0;r:0;r:800;r:0.2;r:0.4;r:0.9;r:0"),
      Cmd("pointLight.create;r:1e7;r:-1e7;r:5e6;r:2e6;r:3e4;r:0;r:1;r:2e4"), Cmd("pointLight.isAlive;d:2"),
      Cmd("pointLight.destroy;d:2"), Cmd("pointLight.destroy;d:2"), Cmd("pointLight.isAlive;d:2"),
      Cmd("pointLight.isAlive;d:9"), Cmd("pointLight.create;r:5;r:6;r:7;r:300;r:1;r:1;r:0;r:3"),
      Cmd("pointLight.setEnabled;d:1;b:0"), Cmd("pointLight.setEnabled;d:2;b:1"),
      Cmd("pointLight.setPosition;d:3;r:1;r:2;r:3"), Cmd("pointLight.setPosition;d:3;r:nan;r:2;r:3"),
      Cmd("pointLight.setColorIntensity;d:4;r:0.1;r:0.2;r:0.3;r:4"),
      Cmd("pointLight.setColorIntensity;d:4;r:0.1;r:-0.2;r:0.3;r:4"), Cmd("pointLight.setRadius;d:4;r:0"),
      Cmd("pointLight.setRadius;d:4;r:0.25"), Cmd("pointLight.setRadius;d:4;r:-3"), Cmd("pointLight.setRadius;d:5;r:400"),
      Cmd("pointLight.setRadius;d:3;r:4000")});
  add("pointLight.shadow", {
      Cmd("pointLight.setShadowConfig;d:1;i:512;r:1"), Cmd("pointLight.create;r:0;r:0;r:120;r:600;r:1;r:0.8;r:0.6;r:2"),
      Cmd("pointLight.create;r:400;r:0;r:120;r:600;r:0.6;r:0.8;r:1;r:2"),
      Cmd("pointLight.setShadowConfig;d:1;i:100;r:1"), Cmd("pointLight.setShadowConfig;d:1;i:4096;r:1"),
      Cmd("pointLight.setShadowConfig;d:1;i:768;r:1"), Cmd("pointLight.setShadowConfig;d:1;i:1024;r:-0.01"),
      Cmd("pointLight.setShadowConfig;d:1;i:1024;r:10.01"), Cmd("pointLight.setShadowConfig;d:2;i:128;r:0"),
      Cmd("pointLight.setShadowConfig;d:1;i:2048;r:10"), Cmd("pointLight.setShadowEnabled;d:2;b:1"),
      Cmd("pointLight.setShadowEnabled;d:1;b:1"), Cmd("pointLight.setShadowEnabled;d:2;b:0"),
      Cmd("pointLight.setShadowEnabled;d:3;b:1")});
  {
    std::vector<std::string> full;
    for (int i = 0; i < 17; ++i) {
      char buf[160];
      std::snprintf(buf, sizeof(buf), "pointLight.create;r:%d;r:%d;r:%d;r:%d;r:%g;r:%g;r:%g;r:%g", i * 250 - 2000,
                    (i % 5) * 300 - 600, 60 + i * 10, 300 + i * 50, 0.1 * (i % 10), 1.0 - 0.05 * i, 0.5, 0.5 + 0.25 * i);
      full.push_back(Cmd(buf));
    }
    full.push_back(Cmd("pointLight.destroy;d:16"));
    full.push_back(Cmd("pointLight.create;r:1;r:2;r:3;r:400;r:1;r:1;r:1;r:1"));
    full.push_back(Cmd("pointLight.create;r:1;r:2;r:3;r:400;r:1;r:1;r:1;r:1"));
    add("pointLight.capacity", std::move(full));
  }

  // What the editor's WarVKInitCommands writes for a typical map, followed
  // by a map script's own commands.
  add("map.typical", {
      Cmd("sun.setDirection;r:-0.42;r:0.31;r:-0.85"), Cmd("sun.setColorIntensity;r:1;r:0.93;r:0.82;r:1.15"),
      Cmd("lightingCycle.setCelestialMotionEnabled;b:0"), Cmd("lightingCycle.setTimeColorGradingEnabled;b:0"),
      Cmd("csm.setLayout;i:4;r:6000"), Cmd("csm.setTuning;r:0.0004;r:300"), Cmd("lightingClock.holdTime;r:17.25"),
      Cmd("pointLight.create;r:1024;r:-512;r:96;r:700;r:1;r:0.55;r:0.2;r:2.5"),
      Cmd("pointLight.setShadowConfig;d:1;i:1024;r:1.5"), Cmd("pointLight.setShadowEnabled;d:1;b:1"),
      Cmd("pointLight.create;r:-640;r:300;r:150;r:450;r:0.4;r:0.6;r:1;r:1.5"),
      Cmd("pointLight.create;r:0;r:0;r:40;r:250;r:1;r:1;r:1;r:0.8"), Cmd("pointLight.setEnabled;d:3;b:0"),
      Cmd("lightingCycle.setCelestialMotionEnabled;b:1"), Cmd("dayNight.setSpeed;r:1")});
  add("map.defaultsOnly", {Cmd("system.protocolVersion")});
  return c;
}

const char* ErrorName(japi::ErrorCode e) {
  switch (e) {
#define E(n) case japi::ErrorCode::n: return #n;
    E(None) E(PayloadTooLong) E(NonAscii) E(ControlCharacter) E(EmptyToken) E(TooManyArguments)
    E(UnsupportedVersion) E(MissingCommand) E(UnknownCommand) E(CarrierMismatch) E(ArgumentCountMismatch)
    E(InvalidInteger) E(IntegerOverflow) E(InvalidBoolean) E(InvalidId) E(InvalidReal) E(RealOutOfRange)
    E(BackendUnavailable) E(UnsupportedFeature) E(BackendRejected) E(InternalError) E(BackendContractViolation)
    E(InvalidArgumentType)
#undef E
  }
  return "?";
}

const char* CarrierName(japi::Carrier c) {
  switch (c) {
    case japi::Carrier::Preloader: return "Preloader";
    case japi::Carrier::Hotkey: return "Hotkey";
    case japi::Carrier::LocalizedString: return "LocalizedString";
  }
  return "?";
}

std::string F(float v) {
  char buf[48];
  if (std::isnan(v)) return "\"nan\"";
  if (std::isinf(v)) return v > 0 ? "\"inf\"" : "\"-inf\"";
  // -0 keeps its sign through JSON readers that turn "-0" into an integer.
  if (v == 0.0f && std::signbit(v)) return "-0.0";
  std::snprintf(buf, sizeof(buf), "%.9g", double(v));
  return buf;
}

std::string F3(float a, float b, float c) { return "[" + F(a) + "," + F(b) + "," + F(c) + "]"; }
std::string B(bool v) { return v ? "true" : "false"; }

std::string Escape(const std::string& s) {
  std::string out;
  for (unsigned char ch : s) {
    if (ch == '"' || ch == '\\') { out += '\\'; out += char(ch); }
    else if (ch < 0x20 || ch >= 0x7f) { char buf[8]; std::snprintf(buf, sizeof(buf), "\\u%04x", ch); out += buf; }
    else out += char(ch);
  }
  return out;
}

struct LightIds {
  std::vector<std::pair<int32_t, int32_t>> publicToInternal;
};

std::string State(const LightIds& ids) {
  const auto& s = g_settings;
  std::string j = "{";
  j += "\"sun\":{\"enabled\":" + B(s.sun.enabled) + ",\"direction\":" + F3(s.sun.direction.x, s.sun.direction.y,
       s.sun.direction.z) + ",\"color\":" + F3(s.sun.color.x, s.sun.color.y, s.sun.color.z) + ",\"intensity\":" +
       F(s.sun.intensity) + "}";
  const auto& d = s.dayNight;
  j += ",\"dayNight\":{\"enabled\":" + B(d.enabled) + ",\"celestialMotionEnabled\":" + B(d.celestialMotionEnabled) +
       ",\"timeColorGradingEnabled\":" + B(d.timeColorGradingEnabled) + ",\"clockMode\":" +
       std::to_string(int(d.clockMode)) + ",\"renderTimeHours\":" + F(d.renderTimeHours) +
       ",\"independentDayLengthSeconds\":" + F(d.independentDayLengthSeconds) +
       ",\"customColorTemperatureProfile\":" + B(d.customColorTemperatureProfile) + ",\"kelvin\":[" +
       F(d.midnightKelvin) + "," + F(d.dawnKelvin) + "," + F(d.noonKelvin) + "," + F(d.duskKelvin) + "]}";
  const auto& sh = s.shadows;
  j += ",\"shadows\":{\"enabled\":" + B(sh.enabled) + ",\"cascadeCount\":" + std::to_string(sh.csm.cascadeCount) +
       ",\"maxDistance\":" + F(sh.csm.maxDistance) + ",\"receiverBias\":" + F(sh.receiverBias) +
       ",\"cascadeBlendRange\":" + F(sh.cascadeBlendRange) + ",\"pointLightsEnabled\":" + B(sh.pointLightsEnabled) +
       ",\"pointShadowEnabled\":" + B(sh.pointShadowEnabled) + ",\"pointShadowResolution\":" +
       std::to_string(sh.pointShadowResolution) + ",\"pointShadowBias\":" + F(sh.pointShadowBias) + "}";
  j += ",\"pointLights\":[";
  bool first = true;
  for (const dxvk::War3PointLight& l : dxvk::War3LightManager::Instance().GetActiveLights()) {
    int32_t publicId = 0;
    for (const auto& p : ids.publicToInternal)
      if (p.second == l.id) publicId = p.first;
    if (!first) j += ",";
    first = false;
    j += "{\"id\":" + std::to_string(publicId) + ",\"active\":" + B(l.active) + ",\"position\":" +
         F3(l.position.x, l.position.y, l.position.z) + ",\"range\":" + F(l.position.w) + ",\"color\":" +
         F3(l.color.x, l.color.y, l.color.z) + ",\"intensity\":" + F(l.color.w) + ",\"shadowIntensity\":" +
         F(l.params.x) + "}";
  }
  j += "]}";
  return j;
}

std::string Run(const Sequence& seq) {
  LightIds ids;
  std::string j = "{\"name\":\"" + std::string(seq.name) + "\",\"steps\":[";
  bool first = true;
  for (const std::string& command : seq.commands) {
    // The carrier the command is declared with; unknown names go on the
    // preloader.
    japi::Carrier carrier = japi::Carrier::Preloader;
    const std::string prefix = "warvk:v1;";
    if (command.compare(0, prefix.size(), prefix) == 0) {
      const std::string rest = command.substr(prefix.size());
      static_cast<void>(japi::CommandCarrier(rest.substr(0, rest.find(';')), carrier));
    }
    const size_t before = dxvk::War3LightManager::Instance().GetActiveLights().size();
    const japi::Reply reply = japi::Dispatch(carrier, command);
    if (reply.ok() && reply.kind == japi::ResultKind::Integer &&
        command.find("pointLight.create;") != std::string::npos) {
      const auto lights = dxvk::War3LightManager::Instance().GetActiveLights();
      if (lights.size() == before + 1u)
        ids.publicToInternal.push_back({reply.integer, lights.back().id});
    }
    if (!first) j += ",";
    first = false;
    j += "{\"command\":\"" + Escape(command) + "\",\"carrier\":\"" + CarrierName(carrier) + "\",\"consumed\":" +
         B(reply.consumed) + ",\"error\":" + std::to_string(int32_t(reply.error)) + ",\"errorName\":\"" +
         ErrorName(reply.error) + "\"";
    if (reply.ok()) {
      switch (reply.kind) {
        case japi::ResultKind::Void: j += ",\"result\":null"; break;
        case japi::ResultKind::Integer: j += ",\"result\":" + std::to_string(reply.integer); break;
        case japi::ResultKind::Real: j += ",\"result\":" + F(reply.real); break;
        case japi::ResultKind::Text: j += ",\"result\":\"" + Escape(reply.text) + "\""; break;
      }
    }
    j += "}";
  }
  j += "],\"state\":" + State(ids) + "}";
  return j;
}

} // namespace

int main(int argc, char** argv) {
  const auto corpus = Corpus();
  if (argc < 2) {
    std::printf("usage: warvk_command_vectors --count | --initial | <sequence index>\n");
    return 2;
  }
  if (std::strcmp(argv[1], "--count") == 0) {
    std::printf("%zu\n", corpus.size());
    return 0;
  }
  if (std::strcmp(argv[1], "--initial") == 0) {
    std::printf("%s\n", State(LightIds()).c_str());
    return 0;
  }
  const long index = std::strtol(argv[1], nullptr, 10);
  if (index < 0 || size_t(index) >= corpus.size())
    return 2;
  std::printf("%s\n", Run(corpus[size_t(index)]).c_str());
  return 0;
}
