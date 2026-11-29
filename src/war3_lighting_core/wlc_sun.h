// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
#pragma once

// The day/night sun of WarVK, and the light the world is lit with.
//
// This is the code of War3SunCycle (src/d3d9/war3/effects/war3_sun_cycle.h),
// the frame resolver's ambient (war3_settings_resolver.cpp) and the world
// lighting the proxy sends (war3_proxy_frame.cpp SendWorldLighting), moved
// here without change so that the Audastra viewport lights a map as the game
// with WarVK does. The settings below are the subset of War3RenderSettings
// these read, with the same names and defaults.

#include "wlc_math.h"

#include <array>
#include <chrono>
#include <cstdint>

namespace war3_lighting {

enum class ClockMode : std::uint8_t { GameTime = 0, Held = 1, Independent = 2 };
enum class ShadowAltitudeMode : std::uint8_t { SineAltitude = 0, TimeLinear = 1 };

// War3DirectionalLightSettings.
struct DirectionalLight {
  bool enabled = true;
  Vec4 direction = Vec4(-0.3f, -1.0f, -0.2f, 0.0f);
  Vec4 color = Vec4(1.0f, 1.0f, 1.0f, 0.0f);
  float intensity = 1.0f;
};

// The fields of War3DayNightSettings the sun and the ambient read.
struct DayNight {
  bool enabled = true;
  bool celestialMotionEnabled = true;
  bool timeColorGradingEnabled = true;
  ClockMode clockMode = ClockMode::GameTime;
  float renderTimeHours = 12.0f;
  bool customColorTemperatureProfile = false;
  float midnightKelvin = 9000.0f;
  float dawnKelvin = 2500.0f;
  float noonKelvin = 6500.0f;
  float duskKelvin = 2500.0f;
  bool affectAmbient = true;
  Vec4 dayAmbient = Vec4(0.28f, 0.28f, 0.28f, 1.0f);
  Vec4 nightAmbient = Vec4(0.08f, 0.10f, 0.16f, 1.0f);
  float dayTransitionStartDeg = -2.0f;
  float dayTransitionEndDeg = 8.0f;
};

// The fields of War3ShadowSettings the sun reads.
struct SunShadow {
  float strength = 0.75f;
  ShadowAltitudeMode altitudeMode = ShadowAltitudeMode::SineAltitude;
  float shadowLengthScale = 0.9f;
  float shadowMaxLengthScale = 0.8f;
  float nightShadowScale = 1.0f;
  bool lockSun = false;
  float lockSunTime = 0.5f;
};

// War3SunTintKey and War3SunStyleSettings (the player's sun, Ctrl+F1).
struct SunTintKey {
  float r = 1.0f, g = 1.0f, b = 1.0f;
  float intensity = 1.0f;
};
struct SunStyle {
  bool realShadowLength = false;
  float noonAltitudeDeg = 60.0f;
  bool customTint = false;
  bool pathSet = false;
  float pathNorth = -0.5f;
  static constexpr std::size_t KeyCount = 6;
  static constexpr float KeyHours[KeyCount] = {0.0f, 6.0f, 9.0f, 12.0f, 15.0f, 18.0f};
  std::array<SunTintKey, KeyCount> tint = {{
      {0.60f, 0.74f, 1.00f, 0.46f},
      {1.00f, 0.54f, 0.18f, 0.14f},
      {1.00f, 0.96f, 0.89f, 1.00f},
      {1.00f, 0.98f, 0.93f, 1.00f},
      {1.00f, 0.95f, 0.86f, 1.00f},
      {1.00f, 0.50f, 0.16f, 0.14f},
  }};
};

// War3RenderSettings::ambient.
struct AmbientOverride {
  bool overrideEnabled = false;
  bool autoOverride = false;
  Vec4 color = Vec4(0.0f, 0.0f, 0.0f, 0.0f);
};

struct LightingSettings {
  DirectionalLight sun;
  SunShadow shadows;
  DayNight dayNight;
  AmbientOverride ambient;
  SunStyle sunStyle;
};

// War3SunCycle. Stateful only for Resolve's smoothing of the game's clock;
// Evaluate is the light at a given time of day.
class SunCycle {
public:
  struct Result {
    float time01 = 0.0f;
    float renderTimeHours = 0.0f;
    float realAltitudeRad = 0.0f;
    float shadowAltRad = 0.0f;
    float transitionRad = 0.0f;
    // The light of the frame (sun by day, moon by night): the direction its
    // shadow is cast along and its colour.
    Vec4 direction = Vec4(0.0f);
    Vec4 color = Vec4(0.0f);
    float shadowStrength = 0.0f;
    Vec4 shadowTint = Vec4(1.0f, 1.0f, 1.0f, 0.0f);
    bool day = true;
    float castAltitudeRad = 0.0f;
    // The direction the world is shaded from (light 0).
    Vec4 lightDirection = Vec4(0.0f);
    float lightElevationRad = 0.0f;
    float dialX = 0.0f;
    float dialY = 0.0f;
  };

  // realGameTime: the game's clock in hours, outside 0..24 while unknown.
  Result Resolve(const LightingSettings& settings, float realGameTime,
                 std::chrono::steady_clock::time_point now);

  static Result Evaluate(const LightingSettings& settings, float time01);

  static float PathNorth(const SunStyle& style);
  static float LightElevationRad(const SunStyle& style, float phase01);
  static float SunElevationDeg(const SunStyle& style, float time01);
  static float GroundShare(float elevationRad);
  static float ShadeAltitudeRad(float elevationRad);
  static Vec4 SunLight(float deg, float evening);
  static Vec4 MoonLight(float deg);
  static Vec4 ShadowLook(const Vec4& light, float elevationRad, float sunElevationDeg);
  static Vec4 AmbientBlend(const Vec4& night, const Vec4& day, float dayFactor);
  static Vec4 AmbientTint(const SunStyle& style, float time01, float dayFactor);
  static Vec4 TintAt(const SunStyle& style, float hours);
  static Vec4 KelvinToRgb(float kelvin);

private:
  bool m_timeInitialized = false;
  std::chrono::steady_clock::time_point m_timeStart;
  bool m_hasValidGameTime = false;
  bool m_timeSmoothingInitialized = false;
  float m_time01Smoothed = 0.0f;
  float m_time01LastRaw = 0.0f;
  float m_time01Speed = 0.0f;
  std::chrono::steady_clock::time_point m_time01LastUpdate;
  std::chrono::steady_clock::time_point m_time01LastRawSample;
  float m_dayLengthSeconds = 480.0f;
  float m_startTime01 = 0.22f;
};

// The frame resolver's day factor (0 night .. 1 day) at a time of day;
// false outside 0..1.
bool DayNightFactor(float time01, const DayNight& dayNight, float& outT);

// The ambient the frame resolver writes into settings.ambient at time01 when
// the time colour grading owns it (War3SettingsFrameResolver::FinishFrame).
// Leaves the settings alone when it does not.
void ApplyTimeAmbient(LightingSettings& settings, float time01);

// The fixed-function world lighting WarVK gives the game for the main world:
// D3D9DeviceEx::War3EffectiveLight0 / War3EffectiveAmbient, as the proxy's
// SendWorldLighting sends them.
struct WorldLighting {
  // Light 0 (WarVKD3D9WorldLighting::sunMode): 0 the game's own; 1 the sun
  // is switched off (disabled, or the physical sky's sun under the horizon):
  // a directional light keeps only its ambient; 2 replaced by the sun below.
  std::uint32_t sunMode = 0;
  float sunDirection[3] = {};  // D3DLIGHT9::Direction, from the light
  float sunColor[3] = {};      // Diffuse and Specular
  float sunAmbient[3] = {};    // light 0's Ambient
  // D3DRS_AMBIENT is replaced by ambientColor (0xAARRGGBB) and the world's
  // materials take it (ambient source MATERIAL).
  bool ambientOverride = false;
  std::uint32_t ambientColor = 0;
  // The world's materials get a white Ambient (the front end's rule).
  bool materialAmbientWhite = true;
};
WorldLighting ComposeWorldLighting(const LightingSettings& settings, bool physicalSky);

// One frame's light at a time of day, for a viewport that draws a still
// scene: the ambient of the hour, the sun fed back into the settings, and the
// world lighting from them. In the game the sun is fed back a frame later;
// for a still time of day the result is the same.
struct FrameLight {
  SunCycle::Result sun;
  LightingSettings settings;  // after the ambient and the sun feedback
  WorldLighting world;
};
FrameLight ResolveFrameLight(const LightingSettings& authored, float time01, bool physicalSky);

} // namespace war3_lighting
