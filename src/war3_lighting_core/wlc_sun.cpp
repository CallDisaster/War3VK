// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
//
// Moved from war3_sun_cycle.h, war3_settings_resolver.cpp and
// war3_proxy_frame.cpp without change to the arithmetic; the comments that
// explain the model are in the originals. Logging is left to the caller.

#include "wlc_sun.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace war3_lighting {
namespace {

// war3_internal_test_config.h: kShadowSunTimeQuantizationEnabled = false,
// kShadowTimeAdaptiveSpeedEnabled = true.
constexpr bool kSunTimeQuantization = false;
constexpr bool kTimeAdaptiveSpeed = true;

constexpr float kMinSunAltitudeDeg = 35.0f;
constexpr float kMaxSunAltitudeDeg = 55.0f;
constexpr float kRealShadowFloorDeg = 3.0f;
constexpr float kMinPathNorth = 0.08f;
constexpr float kGroundShareGamma = 0.42f;
constexpr float kGroundShareFloor = 0.12f;
constexpr float kAmbientOnGround = 2.0f;
constexpr float kShadowDepth = 0.985f;

struct LightKey { float deg, r, g, b, brightness; };

constexpr LightKey kSunMorning[] = {
    {0.00f, 1.000f, 0.460f, 0.220f, 0.120f},  {1.00f, 1.000f, 0.460f, 0.220f, 0.320f},
    {2.00f, 1.000f, 0.513f, 0.220f, 0.493f},  {3.00f, 1.000f, 0.592f, 0.220f, 0.640f},
    {4.50f, 1.000f, 0.677f, 0.236f, 0.735f},  {6.00f, 1.000f, 0.736f, 0.351f, 0.830f},
    {8.00f, 1.000f, 0.791f, 0.461f, 0.880f},  {10.00f, 1.000f, 0.828f, 0.542f, 0.930f},
    {13.00f, 1.000f, 0.867f, 0.630f, 0.957f}, {16.00f, 1.000f, 0.892f, 0.693f, 0.978f},
    {20.00f, 1.000f, 0.915f, 0.753f, 0.988f}, {25.00f, 1.000f, 0.933f, 0.805f, 1.000f},
    {32.00f, 1.000f, 0.950f, 0.852f, 1.000f}, {40.00f, 1.000f, 0.962f, 0.888f, 1.000f},
    {50.00f, 1.000f, 0.971f, 0.916f, 1.000f}, {65.00f, 1.000f, 0.979f, 0.942f, 1.000f},
    {90.00f, 1.000f, 0.985f, 0.962f, 1.000f},
};
constexpr LightKey kSunEvening[] = {
    {0.00f, 1.000f, 0.460f, 0.220f, 0.120f},  {1.00f, 1.000f, 0.460f, 0.220f, 0.320f},
    {2.00f, 1.000f, 0.460f, 0.220f, 0.493f},  {3.00f, 1.000f, 0.507f, 0.220f, 0.640f},
    {4.50f, 1.000f, 0.602f, 0.220f, 0.735f},  {6.00f, 1.000f, 0.670f, 0.220f, 0.830f},
    {8.00f, 1.000f, 0.734f, 0.346f, 0.880f},  {10.00f, 1.000f, 0.781f, 0.440f, 0.930f},
    {13.00f, 1.000f, 0.828f, 0.545f, 0.957f}, {16.00f, 1.000f, 0.861f, 0.621f, 0.978f},
    {20.00f, 1.000f, 0.891f, 0.696f, 0.988f}, {25.00f, 1.000f, 0.916f, 0.761f, 1.000f},
    {32.00f, 1.000f, 0.939f, 0.823f, 1.000f}, {40.00f, 1.000f, 0.955f, 0.869f, 1.000f},
    {50.00f, 1.000f, 0.967f, 0.907f, 1.000f}, {65.00f, 1.000f, 0.979f, 0.942f, 1.000f},
    {90.00f, 1.000f, 0.988f, 0.972f, 1.000f},
};
constexpr LightKey kMoon[] = {
    {0.00f, 1.000f, 0.460f, 0.220f, 0.120f}, {1.50f, 0.820f, 0.560f, 0.560f, 0.220f},
    {3.00f, 0.720f, 0.640f, 0.800f, 0.300f}, {8.00f, 0.620f, 0.720f, 0.960f, 0.400f},
    {20.00f, 0.600f, 0.740f, 1.000f, 0.460f}, {90.00f, 0.600f, 0.740f, 1.000f, 0.460f},
};
constexpr LightKey kAmbient[] = {
    {-90.00f, 0.150f, 0.190f, 0.320f, 1.000f}, {-14.00f, 0.152f, 0.192f, 0.330f, 1.000f},
    {-7.00f, 0.200f, 0.208f, 0.370f, 1.000f},  {-3.00f, 0.245f, 0.235f, 0.380f, 1.000f},
    {0.00f, 0.250f, 0.228f, 0.330f, 1.000f},   {1.50f, 0.250f, 0.228f, 0.300f, 1.000f},
    {4.00f, 0.252f, 0.234f, 0.280f, 1.000f},   {8.00f, 0.258f, 0.248f, 0.262f, 1.000f},
    {12.00f, 0.262f, 0.262f, 0.280f, 1.000f},  {30.00f, 0.262f, 0.277f, 0.315f, 1.000f},
    {90.00f, 0.262f, 0.278f, 0.312f, 1.000f},
};

template <std::size_t N>
Vec4 LightAt(const LightKey (&keys)[N], float deg) {
  std::size_t i = 0;
  while (i + 2 < N && deg > keys[i + 1].deg)
    ++i;
  const LightKey& a = keys[i];
  const LightKey& b = keys[i + 1];
  const float t = std::clamp((deg - a.deg) / (b.deg - a.deg), 0.0f, 1.0f);
  const float k = a.brightness + (b.brightness - a.brightness) * t;
  return Vec4((a.r + (b.r - a.r) * t) * k, (a.g + (b.g - a.g) * t) * k, (a.b + (b.b - a.b) * t) * k, k);
}

float Wrap01(float v) {
  v = std::fmod(v, 1.0f);
  if (v < 0.0f)
    v += 1.0f;
  return v;
}

float Smoothstep01(float v) {
  v = std::min(1.0f, std::max(0.0f, v));
  return v * v * (3.0f - 2.0f * v);
}

} // namespace

SunCycle::Result SunCycle::Resolve(const LightingSettings& settings, float realGameTime,
                                   std::chrono::steady_clock::time_point now) {
  if (!m_timeInitialized) {
    m_timeInitialized = true;
    m_timeStart = now;
    m_timeSmoothingInitialized = false;
    m_time01LastUpdate = now;
    m_time01LastRawSample = now;
    m_time01Speed = 1.0f / std::max(1.0f, m_dayLengthSeconds);
  }

  auto diffSigned01 = [](float a, float b) {
    float d = a - b;
    d -= std::floor(d + 0.5f);
    return d;
  };
  auto diffForward01 = [](float a, float b) {
    float d = a - b;
    d -= std::floor(d);
    return d;
  };

  float rawTime01 = 0.0f;
  const DayNight& dayNight = settings.dayNight;
  const bool hasRealGameTime = realGameTime >= 0.0f && realGameTime <= 24.0f;
  const ClockMode clockMode = dayNight.clockMode;
  if (clockMode != ClockMode::GameTime) {
    rawTime01 = Wrap01(dayNight.renderTimeHours / 24.0f);
    m_timeSmoothingInitialized = false;
  } else if (hasRealGameTime) {
    m_hasValidGameTime = true;
    rawTime01 = Wrap01(realGameTime / 24.0f);
  } else {
    const float elapsed = std::chrono::duration<float>(now - m_timeStart).count();
    rawTime01 = Wrap01(elapsed / m_dayLengthSeconds + m_startTime01);
  }

  const SunShadow& shadows = settings.shadows;
  if (shadows.lockSun) {
    rawTime01 = std::clamp(shadows.lockSunTime, 0.0f, 1.0f);
    m_timeSmoothingInitialized = false;
  }

  float time01 = rawTime01;
  if (clockMode == ClockMode::GameTime && hasRealGameTime && !shadows.lockSun) {
    if (!m_timeSmoothingInitialized) {
      m_timeSmoothingInitialized = true;
      m_time01Smoothed = rawTime01;
      m_time01LastRaw = rawTime01;
      m_time01Speed = 1.0f / std::max(1.0f, m_dayLengthSeconds);
      m_time01LastUpdate = now;
      m_time01LastRawSample = now;
    } else {
      const float dt = std::chrono::duration<float>(now - m_time01LastUpdate).count();
      m_time01LastUpdate = now;
      if (dt > 0.0f && dt < 0.25f)
        m_time01Smoothed = Wrap01(m_time01Smoothed + m_time01Speed * dt);

      const float rawDelta = diffForward01(rawTime01, m_time01LastRaw);
      if (rawDelta > 1e-5f) {
        const float rawDt = std::chrono::duration<float>(now - m_time01LastRawSample).count();
        m_time01LastRawSample = now;
        m_time01LastRaw = rawTime01;
        if constexpr (kTimeAdaptiveSpeed) {
          if (rawDt > 0.0f && rawDt < 2.0f && rawDelta < 0.25f) {
            const float newSpeed = rawDelta / rawDt;
            const float maxSpeed = 1.0f / 5.0f;
            m_time01Speed = std::clamp(newSpeed, 0.0f, maxSpeed);
          } else {
            m_time01Smoothed = rawTime01;
            m_time01Speed = 1.0f / std::max(1.0f, m_dayLengthSeconds);
          }
        } else {
          if (rawDelta >= 0.25f || rawDt >= 2.0f)
            m_time01Smoothed = rawTime01;
          m_time01Speed = 1.0f / std::max(1.0f, m_dayLengthSeconds);
        }
      }

      const float err = diffSigned01(rawTime01, m_time01Smoothed);
      const float absErr = std::abs(err);
      if (absErr > 0.25f) {
        m_time01Smoothed = rawTime01;
      } else {
        constexpr float kPull = 0.05f;
        constexpr float kMaxPullPerFrame = 0.02f;
        const float pull = std::clamp(err * kPull, -kMaxPullPerFrame, kMaxPullPerFrame);
        m_time01Smoothed = Wrap01(m_time01Smoothed + pull);
      }
    }
    time01 = m_time01Smoothed;
  }

  return Evaluate(settings, time01);
}

SunCycle::Result SunCycle::Evaluate(const LightingSettings& settings, float time01) {
  const DayNight& dayNightSettings = settings.dayNight;
  const SunShadow& shadowSettings = settings.shadows;
  const SunStyle& style = settings.sunStyle;

  float sunAnglePhase = (time01 - 0.25f) * 2.0f * 3.14159265f;
  float realAltitudeRad = std::sin(sunAnglePhase) * (3.14159265f / 2.0f);

  float minAltRad = kMinSunAltitudeDeg * (3.14159265f / 180.0f);
  float maxAltRad = kMaxSunAltitudeDeg * (3.14159265f / 180.0f);
  const float halfPi = 3.14159265f / 2.0f;

  auto calcLinearBell01 = [&](float phase01) {
    float p = std::min(1.0f, std::max(0.0f, phase01));
    float tri = 1.0f - std::abs(p * 2.0f - 1.0f);
    return std::min(1.0f, std::max(0.0f, tri));
  };

  float lengthScale = std::clamp(shadowSettings.shadowLengthScale, 0.1f, 2.0f);
  float maxLenScale = std::clamp(shadowSettings.shadowMaxLengthScale, 0.1f, 2.0f);

  auto calcShadowAltitude01 = [&](float altitude01) {
    float t = Smoothstep01(altitude01);
    float minAltForLength = minAltRad;
    if (maxLenScale > 0.0f) {
      float baseTan = std::tan(std::max(0.001f, minAltRad));
      float scaledMinAlt = std::atan(baseTan * (lengthScale / maxLenScale));
      minAltForLength = std::min(scaledMinAlt, maxAltRad - 0.01f);
    }
    float baseAlt = minAltForLength + (maxAltRad - minAltForLength) * t;
    float tanBase = std::tan(std::max(0.001f, baseAlt));
    return std::atan(tanBase / lengthScale);
  };

  float dayPhase = (time01 - 0.25f) / 0.5f;
  float dayAlt01 = 0.0f;
  if (shadowSettings.altitudeMode == ShadowAltitudeMode::TimeLinear)
    dayAlt01 = calcLinearBell01(dayPhase);
  else
    dayAlt01 = std::clamp(realAltitudeRad / halfPi, 0.0f, 1.0f);

  const bool realLength = style.realShadowLength;
  const float noonAltRad = std::clamp(std::isfinite(style.noonAltitudeDeg)
      ? style.noonAltitudeDeg : 60.0f, 10.0f, 90.0f) * (3.14159265f / 180.0f);
  const float realFloorRad = kRealShadowFloorDeg * (3.14159265f / 180.0f);
  auto realShadowAltitude = [&](float pathAltitudeRad) {
    return std::max(realFloorRad, pathAltitudeRad * (noonAltRad / halfPi));
  };
  float shadowAltRad = realLength ? realShadowAltitude(std::max(0.0f, realAltitudeRad))
                                  : calcShadowAltitude01(dayAlt01);

  const float kSunQuantStep = 0.0002f;
  float quantizedTime01 = time01;
  if constexpr (kSunTimeQuantization)
    quantizedTime01 = std::round(time01 / kSunQuantStep) * kSunQuantStep;

  float rawDayPhase = (quantizedTime01 - 0.25f) / 0.5f;
  float sunYaw = -rawDayPhase * 3.14159265f;

  const bool customPath = style.pathSet;
  const float pathNorth = PathNorth(style);
  struct PathPoint { float x, y, cosYaw, sinYaw, altitudeRad; };
  auto pathPoint = [&](float phaseRad) {
    PathPoint p;
    p.x = std::cos(phaseRad);
    p.y = pathNorth * std::sin(phaseRad);
    const float r = std::sqrt(p.x * p.x + p.y * p.y);
    p.cosYaw = r > 1e-6f ? p.x / r : 0.0f;
    p.sinYaw = r > 1e-6f ? p.y / r : (pathNorth >= 0.0f ? 1.0f : -1.0f);
    p.altitudeRad = std::acos(std::min(1.0f, r));
    return p;
  };
  const PathPoint sunPath = pathPoint(rawDayPhase * 3.14159265f);
  if (customPath && realLength && realAltitudeRad > 0.0f)
    shadowAltRad = std::max(realFloorRad, sunPath.altitudeRad);

  float cosAlt = std::cos(shadowAltRad);
  float sinAlt = std::sin(shadowAltRad);
  float cosYaw = customPath ? sunPath.cosYaw : std::cos(sunYaw);
  float sinYaw = customPath ? sunPath.sinYaw : std::sin(sunYaw);

  Vec4 sunPos;
  sunPos.x = cosAlt * cosYaw;
  sunPos.y = cosAlt * sinYaw;
  sunPos.z = sinAlt;
  const Vec4 sunDirection = Vec4(-sunPos.x, -sunPos.y, -sunPos.z, 0.0f);

  Vec4 finalLightDir;
  Vec4 finalLightColor;
  float finalShadowStrength = 0.0f;

  const float kTransitionDeg = 24.0f;
  const float kTransitionRad = kTransitionDeg * (3.14159265f / 180.0f);
  const float kDegrees = 180.0f / 3.14159265f;

  Vec4 dayLightDir = sunDirection;
  const float sunLookRad = realAltitudeRad > 0.0f ? LightElevationRad(style, dayPhase) : 0.0f;
  const float hoursOfDay = Wrap01(time01) * 24.0f;
  const Vec4 dayLight = SunLight(sunLookRad * kDegrees, Smoothstep01((hoursOfDay - 10.5f) / 3.0f));
  const float dayLightFactor = dayLight.w;
  Vec4 dayLightColor = Vec4(dayLight.x, dayLight.y, dayLight.z, 1.0f);

  float moonRealAlt = std::max(0.0f, -realAltitudeRad);
  float nightPhase = 0.0f;
  if (time01 < 0.25f)
    nightPhase = (time01 + 0.25f) / 0.5f;
  else
    nightPhase = (time01 - 0.75f) / 0.5f;
  float moonAlt01 = 0.0f;
  if (shadowSettings.altitudeMode == ShadowAltitudeMode::TimeLinear)
    moonAlt01 = calcLinearBell01(nightPhase);
  else
    moonAlt01 = std::clamp(moonRealAlt / halfPi, 0.0f, 1.0f);
  float moonShadowAlt = realLength ? realShadowAltitude(moonRealAlt) : calcShadowAltitude01(moonAlt01);
  const PathPoint moonPath = pathPoint(nightPhase * 3.14159265f);
  if (customPath && realLength && moonRealAlt > 0.0f)
    moonShadowAlt = std::max(realFloorRad, moonPath.altitudeRad);
  float moonYaw = sunYaw + 3.14159265f;
  float cAlt = std::cos(moonShadowAlt);
  float sAlt = std::sin(moonShadowAlt);
  float cYaw = customPath ? moonPath.cosYaw : std::cos(moonYaw);
  float sYaw = customPath ? moonPath.sinYaw : std::sin(moonYaw);
  Vec4 moonPos;
  moonPos.x = cAlt * cYaw;
  moonPos.y = cAlt * sYaw;
  moonPos.z = sAlt;
  Vec4 nightLightDir = Vec4(-moonPos.x, -moonPos.y, -moonPos.z, 0.0f);

  const float moonLookRad = moonRealAlt > 0.0f ? LightElevationRad(style, nightPhase) : 0.0f;
  const Vec4 nightLight = MoonLight(moonLookRad * kDegrees);
  const float nightLightFactor = nightLight.w;
  Vec4 nightLightColor = Vec4(nightLight.x, nightLight.y, nightLight.z, 1.0f);
  const float nightShadowScale = std::clamp(shadowSettings.nightShadowScale, 0.0f, 1.0f);

  const bool useDayLight = realAltitudeRad >= 0.0f;
  finalLightDir = useDayLight ? dayLightDir : nightLightDir;
  finalLightColor = useDayLight ? dayLightColor : nightLightColor;

  if (dayNightSettings.timeColorGradingEnabled && dayNightSettings.customColorTemperatureProfile) {
    const auto validKelvin = [](float value, float fallback) {
      return std::isfinite(value) ? std::clamp(value, 1000.0f, 20000.0f) : fallback;
    };
    const float keyKelvin[4] = {
        validKelvin(dayNightSettings.midnightKelvin, 9000.0f),
        validKelvin(dayNightSettings.dawnKelvin, 2500.0f),
        validKelvin(dayNightSettings.noonKelvin, 6500.0f),
        validKelvin(dayNightSettings.duskKelvin, 2500.0f),
    };
    const float hours = Wrap01(time01) * 24.0f;
    const std::uint32_t segment = std::min(3u, static_cast<std::uint32_t>(hours / 6.0f));
    const std::uint32_t next = (segment + 1u) & 3u;
    const float segmentT = Smoothstep01((hours - static_cast<float>(segment) * 6.0f) / 6.0f);
    const float kelvin = keyKelvin[segment] + (keyKelvin[next] - keyKelvin[segment]) * segmentT;
    const float brightness = useDayLight ? dayLightFactor : nightLightFactor;
    finalLightColor = KelvinToRgb(kelvin) * brightness;
  }
  if (dayNightSettings.timeColorGradingEnabled && style.customTint)
    finalLightColor = TintAt(style, Wrap01(time01) * 24.0f);

  if (!dayNightSettings.timeColorGradingEnabled)
    finalLightColor = settings.sun.color;

  const float lookRad = useDayLight ? sunLookRad : moonLookRad;
  const Vec4 shadowLook = ShadowLook(finalLightColor, lookRad,
      (useDayLight ? sunLookRad : -moonLookRad) * kDegrees);
  finalShadowStrength = shadowLook.w * (useDayLight ? 1.0f : nightShadowScale);
  Vec4 shadowTint = Vec4(shadowLook.x, shadowLook.y, shadowLook.z, 0.0f);
  const float shadeAltRad = ShadeAltitudeRad(lookRad);
  const float shadeFlat = std::cos(shadeAltRad);
  Vec4 shadeLightDir = useDayLight
      ? Vec4(-shadeFlat * cosYaw, -shadeFlat * sinYaw, -std::sin(shadeAltRad), 0.0f)
      : Vec4(-shadeFlat * cYaw, -shadeFlat * sYaw, -std::sin(shadeAltRad), 0.0f);
  if (!dayNightSettings.celestialMotionEnabled) {
    finalLightDir = settings.sun.direction;
    shadeLightDir = settings.sun.direction;
    finalShadowStrength = settings.shadows.strength;
    shadowTint = Vec4(1.0f, 1.0f, 1.0f, 0.0f);
  }

  Result result;
  result.shadowTint = shadowTint;
  result.lightDirection = shadeLightDir;
  result.lightElevationRad = lookRad;
  result.time01 = time01;
  result.renderTimeHours = Wrap01(time01) * 24.0f;
  result.realAltitudeRad = realAltitudeRad;
  result.shadowAltRad = shadowAltRad;
  result.transitionRad = kTransitionRad;
  result.direction = finalLightDir;
  result.color = finalLightColor;
  result.shadowStrength = finalShadowStrength;
  result.day = useDayLight;
  const float dirLength = std::sqrt(finalLightDir.x * finalLightDir.x +
      finalLightDir.y * finalLightDir.y + finalLightDir.z * finalLightDir.z);
  result.castAltitudeRad = dirLength > 0.0f
      ? std::asin(std::clamp(-finalLightDir.z / dirLength, -1.0f, 1.0f)) : 0.0f;
  if (customPath && dayNightSettings.celestialMotionEnabled) {
    result.dialX = useDayLight ? sunPath.x : moonPath.x;
    result.dialY = useDayLight ? sunPath.y : moonPath.y;
  } else {
    const float flat = std::sqrt(finalLightDir.x * finalLightDir.x + finalLightDir.y * finalLightDir.y);
    const float reach = realLength ? std::cos(result.castAltitudeRad) : 1.0f;
    result.dialX = flat > 1e-6f ? -finalLightDir.x / flat * reach : 0.0f;
    result.dialY = flat > 1e-6f ? -finalLightDir.y / flat * reach : 0.0f;
  }
  return result;
}

float SunCycle::PathNorth(const SunStyle& style) {
  const float v = std::isfinite(style.pathNorth) ? std::clamp(style.pathNorth, -1.0f, 1.0f) : -0.5f;
  if (std::abs(v) >= kMinPathNorth)
    return v;
  return v > 0.0f ? kMinPathNorth : -kMinPathNorth;
}

float SunCycle::LightElevationRad(const SunStyle& style, float phase01) {
  const float phase = std::clamp(phase01, 0.0f, 1.0f) * 3.14159265f;
  if (style.pathSet) {
    const float x = std::cos(phase), y = PathNorth(style) * std::sin(phase);
    return std::acos(std::min(1.0f, std::sqrt(x * x + y * y)));
  }
  const float noonDeg = std::isfinite(style.noonAltitudeDeg) ? style.noonAltitudeDeg : 60.0f;
  return std::clamp(noonDeg, 10.0f, 90.0f) * (3.14159265f / 180.0f) * std::sin(phase);
}

float SunCycle::SunElevationDeg(const SunStyle& style, float time01) {
  time01 -= std::floor(time01);
  const float dayPhase = (time01 - 0.25f) / 0.5f;
  if (dayPhase >= 0.0f && dayPhase <= 1.0f)
    return LightElevationRad(style, dayPhase) * (180.0f / 3.14159265f);
  const float nightPhase = time01 < 0.25f ? (time01 + 0.25f) / 0.5f : (time01 - 0.75f) / 0.5f;
  return -LightElevationRad(style, nightPhase) * (180.0f / 3.14159265f);
}

float SunCycle::GroundShare(float elevationRad) {
  const float sine = std::sin(std::clamp(elevationRad, 0.0f, 3.14159265f * 0.5f));
  return std::max(kGroundShareFloor, std::pow(sine, kGroundShareGamma));
}

float SunCycle::ShadeAltitudeRad(float elevationRad) {
  return std::asin(std::min(1.0f, GroundShare(elevationRad)));
}

Vec4 SunCycle::SunLight(float deg, float evening) {
  const Vec4 a = LightAt(kSunMorning, deg);
  const Vec4 b = LightAt(kSunEvening, deg);
  return a + (b - a) * std::clamp(evening, 0.0f, 1.0f);
}

Vec4 SunCycle::MoonLight(float deg) { return LightAt(kMoon, deg); }

Vec4 SunCycle::ShadowLook(const Vec4& light, float elevationRad, float sunElevationDeg) {
  const float share = GroundShare(elevationRad);
  const Vec4 sky = LightAt(kAmbient, sunElevationDeg) * kAmbientOnGround;
  const auto luminance = [](const Vec4& c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; };
  const auto taken = [share](float beam, float ambient) {
    beam = std::max(0.0f, beam) * share;
    return kShadowDepth * beam / (beam + std::max(ambient, 1e-3f));
  };
  const float strength = taken(luminance(light), luminance(sky));
  if (!(strength > 1e-5f))
    return Vec4(1.0f, 1.0f, 1.0f, 0.0f);
  return Vec4(taken(light.x, sky.x) / strength, taken(light.y, sky.y) / strength,
              taken(light.z, sky.z) / strength, strength);
}

Vec4 SunCycle::AmbientBlend(const Vec4& night, const Vec4& day, float dayFactor) {
  const auto luminance = [](const Vec4& c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; };
  Vec4 ambient = night * (1.0f - dayFactor) + day * dayFactor;
  const float floor = luminance(day) * 0.85f;
  const float now = luminance(ambient);
  if (now > 1e-4f && now < floor)
    ambient = ambient * (floor / now);
  ambient.w = 1.0f;
  return ambient;
}

Vec4 SunCycle::AmbientTint(const SunStyle& style, float time01, float dayFactor) {
  const DayNight defaults{};
  const Vec4 base = AmbientBlend(defaults.nightAmbient, defaults.dayAmbient, dayFactor);
  const Vec4 want = LightAt(kAmbient, SunElevationDeg(style, time01));
  return Vec4(want.x / base.x, want.y / base.y, want.z / base.z, 1.0f);
}

Vec4 SunCycle::TintAt(const SunStyle& style, float hours) {
  constexpr std::size_t n = SunStyle::KeyCount;
  if (!std::isfinite(hours))
    hours = 12.0f;
  hours = std::fmod(hours, 24.0f);
  if (hours < 0.0f)
    hours += 24.0f;
  std::size_t i = n - 1u;
  for (std::size_t k = 0; k < n; ++k)
    if (hours >= SunStyle::KeyHours[k])
      i = k;
  const std::size_t j = (i + 1u) % n;
  const float start = SunStyle::KeyHours[i];
  const float end = j == 0u ? 24.0f : SunStyle::KeyHours[j];
  float t = end > start ? (hours - start) / (end - start) : 0.0f;
  t = std::clamp(t, 0.0f, 1.0f);
  const auto ease = [](float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    return v * v * (3.0f - 2.0f * v);
  };
  float colourT = ease(t), brightT = colourT;
  switch (i) {
    case 0u:
      brightT = ease((t - 11.0f / 12.0f) * 12.0f);
      colourT = ease((t - 23.0f / 24.0f) * 24.0f);
      break;
    case 1u:
      colourT = 1.0f - std::pow(1.0f - t, 3.0f);
      brightT = 1.0f - std::pow(1.0f - t, 10.0f);
      break;
    case 4u:
      colourT = std::pow(t, 3.0f);
      brightT = std::pow(t, 10.0f);
      break;
    case 5u:
      brightT = ease(t * 12.0f);
      colourT = ease(t * 24.0f);
      break;
    default:
      break;
  }
  const auto light = [](const SunTintKey& key) {
    const auto channel = [](float v) { return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 1.0f; };
    return Vec4(channel(key.r), channel(key.g), channel(key.b),
                std::isfinite(key.intensity) ? std::clamp(key.intensity, 0.0f, 3.0f) : 1.0f);
  };
  const Vec4 a = light(style.tint[i]);
  const Vec4 b = light(style.tint[j]);
  const float k = a.w + (b.w - a.w) * brightT;
  return Vec4((a.x + (b.x - a.x) * colourT) * k, (a.y + (b.y - a.y) * colourT) * k,
              (a.z + (b.z - a.z) * colourT) * k, k);
}

Vec4 SunCycle::KelvinToRgb(float k) {
  float temp = k / 100.0f;
  float r, g, b;
  if (temp <= 66.0f) {
    r = 255.0f;
  } else {
    r = temp - 60.0f;
    r = 329.698727446f * std::pow(r, -0.1332047592f);
    r = std::min(255.0f, std::max(0.0f, r));
  }
  if (temp <= 66.0f) {
    g = temp;
    g = 99.4708025861f * std::log(g) - 161.1195681661f;
    g = std::min(255.0f, std::max(0.0f, g));
  } else {
    g = temp - 60.0f;
    g = 288.1221695283f * std::pow(g, -0.0755148492f);
    g = std::min(255.0f, std::max(0.0f, g));
  }
  if (temp >= 66.0f) {
    b = 255.0f;
  } else if (temp <= 19.0f) {
    b = 0.0f;
  } else {
    b = temp - 10.0f;
    b = 138.5177312231f * std::log(b) - 305.0447927307f;
    b = std::min(255.0f, std::max(0.0f, b));
  }
  return Vec4(r / 255.0f, g / 255.0f, b / 255.0f, 1.0f);
}

bool DayNightFactor(float time01, const DayNight& dayNight, float& outT) {
  if (time01 < 0.0f || time01 > 1.0f)
    return false;
  const float pi = 3.14159265f;
  float sunAnglePhase = (time01 - 0.25f) * 2.0f * pi;
  float realAltitudeRad = std::sin(sunAnglePhase) * (pi / 2.0f);
  float altDeg = realAltitudeRad * (180.0f / pi);
  float startDeg = dayNight.dayTransitionStartDeg;
  float endDeg = dayNight.dayTransitionEndDeg;
  if (endDeg <= startDeg)
    endDeg = startDeg + 0.01f;
  float t = (altDeg - startDeg) / (endDeg - startDeg);
  t = std::max(0.0f, std::min(1.0f, t));
  t = t * t * (3.0f - 2.0f * t);
  outT = t;
  return true;
}

void ApplyTimeAmbient(LightingSettings& settings, float time01) {
  const DayNight& dayNight = settings.dayNight;
  if (dayNight.enabled && dayNight.timeColorGradingEnabled) {
    if (settings.shadows.lockSun)
      time01 = std::clamp(settings.shadows.lockSunTime, 0.0f, 1.0f);
    float t = 0.0f;
    if (DayNightFactor(time01, dayNight, t)) {
      if (dayNight.affectAmbient) {
        if (!settings.ambient.overrideEnabled || settings.ambient.autoOverride) {
          settings.ambient.overrideEnabled = true;
          settings.ambient.autoOverride = true;
          Vec4 ambient = SunCycle::AmbientBlend(dayNight.nightAmbient, dayNight.dayAmbient, t) *
                         SunCycle::AmbientTint(settings.sunStyle, time01, t);
          ambient.x = std::clamp(ambient.x, 0.0f, 1.0f);
          ambient.y = std::clamp(ambient.y, 0.0f, 1.0f);
          ambient.z = std::clamp(ambient.z, 0.0f, 1.0f);
          ambient.w = 1.0f;
          settings.ambient.color = ambient;
        }
      } else if (settings.ambient.autoOverride) {
        settings.ambient.overrideEnabled = false;
        settings.ambient.autoOverride = false;
      }
    }
  } else if (settings.ambient.autoOverride) {
    settings.ambient.overrideEnabled = false;
    settings.ambient.autoOverride = false;
  }
}

WorldLighting ComposeWorldLighting(const LightingSettings& settings, bool physicalSky) {
  WorldLighting lighting;
  lighting.materialAmbientWhite = true;
  const DirectionalLight& sun = settings.sun;
  const AmbientOverride& ambient = settings.ambient;
  const auto finite3 = [](const Vec4& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
  };
  if (!sun.enabled || (physicalSky && sun.direction.z >= 0)) {
    lighting.sunMode = 1u;
  } else if ((sun.direction.x != 0.0f || sun.direction.y != 0.0f || sun.direction.z != 0.0f) &&
             finite3(sun.direction) && finite3(sun.color) && std::isfinite(sun.intensity)) {
    lighting.sunMode = 2u;
    const float r = sun.color.x * sun.intensity;
    const float g = sun.color.y * sun.intensity;
    const float b = sun.color.z * sun.intensity;
    lighting.sunDirection[0] = sun.direction.x;
    lighting.sunDirection[1] = sun.direction.y;
    lighting.sunDirection[2] = sun.direction.z;
    lighting.sunColor[0] = r;
    lighting.sunColor[1] = g;
    lighting.sunColor[2] = b;
    lighting.sunAmbient[0] = r * 0.2f;
    lighting.sunAmbient[1] = g * 0.2f;
    lighting.sunAmbient[2] = b * 0.2f;
    if (ambient.overrideEnabled && finite3(ambient.color)) {
      lighting.sunAmbient[0] = std::max(lighting.sunAmbient[0], ambient.color.x);
      lighting.sunAmbient[1] = std::max(lighting.sunAmbient[1], ambient.color.y);
      lighting.sunAmbient[2] = std::max(lighting.sunAmbient[2], ambient.color.z);
    }
  }
  if (ambient.overrideEnabled && finite3(ambient.color)) {
    lighting.ambientOverride = true;
    const auto byte = [](float v) {
      return static_cast<std::uint32_t>(static_cast<int>(std::max(0.0f, std::min(1.0f, v)) * 255.0f) & 0xFF);
    };
    lighting.ambientColor = 0xFF000000u | (byte(ambient.color.x) << 16) | (byte(ambient.color.y) << 8) |
                            byte(ambient.color.z);
  }
  return lighting;
}

FrameLight ResolveFrameLight(const LightingSettings& authored, float time01, bool physicalSky) {
  FrameLight out;
  out.settings = authored;
  ApplyTimeAmbient(out.settings, time01);
  const float sunTime = out.settings.shadows.lockSun
      ? std::clamp(out.settings.shadows.lockSunTime, 0.0f, 1.0f) : time01;
  out.sun = SunCycle::Evaluate(out.settings, sunTime);
  out.settings.dayNight.renderTimeHours = out.sun.renderTimeHours;
  if (out.settings.dayNight.celestialMotionEnabled)
    out.settings.sun.direction = out.sun.lightDirection;
  if (out.settings.dayNight.timeColorGradingEnabled)
    out.settings.sun.color = out.sun.color;
  out.world = ComposeWorldLighting(out.settings, physicalSky);
  return out;
}

} // namespace war3_lighting
