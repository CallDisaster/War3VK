// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
//
// Moved from d3d9_war3_csm.cpp without change to the arithmetic; the
// original's comments explain each step and the measurements behind it.

#include "wlc_csm.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace war3_lighting {
namespace {

float Dot3(const Vec4& a, const Vec4& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Vec4 Cross3(const Vec4& a, const Vec4& b) {
  return Vec4(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x, 0.0f);
}

Vec4 Normalize3(Vec4 v) {
  const float len2 = Dot3(v, v);
  if (len2 <= (std::numeric_limits<float>::min)())
    return v;
  const float invLen = 1.0f / std::sqrt(len2);
  v.x *= invLen;
  v.y *= invLen;
  v.z *= invLen;
  v.w = 0.0f;
  return v;
}

Mat4 OrthoOffCenterLH(float left, float right, float bottom, float top, float nearZ, float farZ) {
  const float invW = 1.0f / (right - left);
  const float invH = 1.0f / (top - bottom);
  const float invD = 1.0f / (farZ - nearZ);
  Mat4 m;
  m[0] = Vec4(2.0f * invW, 0.0f, 0.0f, 0.0f);
  m[1] = Vec4(0.0f, 2.0f * invH, 0.0f, 0.0f);
  m[2] = Vec4(0.0f, 0.0f, invD, 0.0f);
  m[3] = Vec4(-(right + left) * invW, -(top + bottom) * invH, -nearZ * invD, 1.0f);
  return m;
}

// util_math.h fclamp: NaN gives the lower bound.
float FClamp(float value, float lower, float upper) { return std::fmin(std::fmax(value, lower), upper); }

} // namespace

void CsmCalculator::SetGroundHint(float z, std::uint64_t frameSerial) {
  if (!std::isfinite(z) || frameSerial == 0u)
    return;
  m_groundHint = z;
  m_groundHintSerial = frameSerial;
}

bool CsmCalculator::ExtractPerspectiveNearFar(const Mat4& proj, float& outNear, float& outFar) {
  const float m22 = proj[2][2];
  const float m23 = proj[2][3];
  const float m32 = proj[3][2];
  const float m33 = proj[3][3];
  constexpr float kEps = 1e-2f;
  if (std::abs(m33) > kEps)
    return false;
  if (std::abs(m22) <= (std::numeric_limits<float>::min)())
    return false;
  float zn = 0.0f;
  float zf = 0.0f;
  if (std::abs(m23 - 1.0f) <= kEps) {
    zn = -m32 / m22;
    const float denom = (m22 - 1.0f);
    if (std::abs(denom) <= (std::numeric_limits<float>::min)())
      return false;
    zf = (m22 * zn) / denom;
  } else if (std::abs(m23 + 1.0f) <= kEps) {
    zn = m32 / m22;
    const float denom = (m22 + 1.0f);
    if (std::abs(denom) <= (std::numeric_limits<float>::min)())
      return false;
    zf = (m22 * zn) / denom;
  } else {
    return false;
  }
  if (!(zn > 0.0f) || !(zf > zn))
    return false;
  outNear = zn;
  outFar = zf;
  return true;
}

CsmData CsmCalculator::Compute(const CsmCamera& camera, const Vec4& lightDirWorld, const CsmConfig& config) {
  CsmData out;
  if (!camera.valid)
    return out;

  const std::uint32_t cascadeCount = std::min<std::uint32_t>(std::max<std::uint32_t>(config.cascadeCount, 1u), 4u);
  out.cascadeCount = cascadeCount;

  float camNear = 0.0f, camFar = 0.0f;
  if (!ExtractPerspectiveNearFar(camera.proj, camNear, camFar)) {
    out.cascadeCount = 0;
    return out;
  }

  const float maxFar = (std::min)(camFar, (std::max)(config.maxDistance, camNear + 1.0f));
  const float lambda = FClamp(config.splitLambda, 0.0f, 1.0f);

  std::array<float, 5> splits = {};
  splits[0] = camNear;
  for (std::uint32_t i = 1; i <= cascadeCount; i++) {
    const float p = float(i) / float(cascadeCount);
    const float logSplit = camNear * std::pow(maxFar / camNear, p);
    const float uniSplit = camNear + (maxFar - camNear) * p;
    splits[i] = uniSplit + (logSplit - uniSplit) * lambda;
  }

  const Mat4& invProj = camera.invProj;
  const Mat4& invView = camera.invView;

  const std::array<Vec4, 4> ndcCorners = {
      Vec4(-1.0f, -1.0f, 1.0f, 1.0f),
      Vec4(1.0f, -1.0f, 1.0f, 1.0f),
      Vec4(1.0f, 1.0f, 1.0f, 1.0f),
      Vec4(-1.0f, 1.0f, 1.0f, 1.0f),
  };

  Vec4 lightDir0 = Normalize3(lightDirWorld);
  if (Dot3(lightDir0, lightDir0) <= (std::numeric_limits<float>::min)()) {
    lightDir0 = Vec4(-0.3f, -0.2f, -1.0f, 0.0f);
    lightDir0 = Normalize3(lightDir0);
  }

  // World up is Z. Where the light is nearly vertical the original swaps in
  // the Y axis as the helper the light's sign is checked against.
  const Vec4 yUp = Vec4(0.0f, 1.0f, 0.0f, 0.0f);
  const Vec4 zUp = Vec4(0.0f, 0.0f, 1.0f, 0.0f);
  Vec4 up = zUp;
  if (std::abs(Dot3(up, lightDir0)) > 0.95f)
    up = (std::abs(Dot3(up, yUp)) > 0.5f) ? zUp : yUp;

  Vec4 lightDir = lightDir0;
  if (Dot3(lightDir, up) > 0.0f)
    lightDir = Vec4(-lightDir.x, -lightDir.y, -lightDir.z, 0.0f);

  out.lightDirection = lightDir;
  out.worldUp = zUp;

  const Vec4 f = lightDir;
  auto buildRightFromHelper = [&](const Vec4& forward) {
    const float ax = std::abs(forward.x);
    const float ay = std::abs(forward.y);
    const float az = std::abs(forward.z);
    Vec4 helper = Vec4(1.0f, 0.0f, 0.0f, 0.0f);
    if (ax <= ay && ax <= az)
      helper = Vec4(1.0f, 0.0f, 0.0f, 0.0f);
    else if (ay <= az)
      helper = Vec4(0.0f, 1.0f, 0.0f, 0.0f);
    else
      helper = Vec4(0.0f, 0.0f, 1.0f, 0.0f);
    Vec4 right = Normalize3(Cross3(helper, forward));
    if (Dot3(right, right) <= 1e-6f)
      right = Normalize3(Cross3(up, forward));
    return right;
  };

  Vec4 r = Vec4(0.0f);
  if (m_lightBasisInitialized) {
    const float proj = Dot3(m_prevLightRight, f);
    r = Vec4(m_prevLightRight.x - f.x * proj, m_prevLightRight.y - f.y * proj,
             m_prevLightRight.z - f.z * proj, 0.0f);
    r = Normalize3(r);
  }
  if (Dot3(r, r) <= 1e-6f)
    r = buildRightFromHelper(f);

  Vec4 u = Normalize3(Cross3(f, r));
  if (Dot3(u, u) <= 1e-6f) {
    r = buildRightFromHelper(f);
    u = Normalize3(Cross3(f, r));
  }
  if (m_lightBasisInitialized && Dot3(u, m_prevLightUp) < 0.0f) {
    r = Vec4(-r.x, -r.y, -r.z, 0.0f);
    u = Vec4(-u.x, -u.y, -u.z, 0.0f);
  }
  m_prevLightRight = r;
  m_prevLightUp = u;
  m_lightBasisInitialized = true;

  // The oblique fit's limits, as the original's environment parsing gives
  // them.
  const float obliqueTargetDistance = std::isfinite(config.obliqueTargetDistance) &&
      config.obliqueTargetDistance > 0.0f ? config.obliqueTargetDistance : 1650.0f;
  float obliqueDeg = config.obliqueMinDegrees;
  if (!(std::isfinite(obliqueDeg) && obliqueDeg >= 2.0f && obliqueDeg <= 45.0f))
    obliqueDeg = 2.0f;
  const float obliqueRad = obliqueDeg * (3.14159265f / 180.0f);
  const float obliqueMinSin = std::sin(obliqueRad);
  const float obliqueMaxShear = std::cos(obliqueRad) / std::sin(obliqueRad) + 0.05f;

  const bool oblique = config.oblique && lightDir.z < -obliqueMinSin;
  float obliqueKx = 0.0f, obliqueKy = 0.0f;
  if (oblique) {
    obliqueKx = lightDir.x / lightDir.z;
    obliqueKy = lightDir.y / lightDir.z;
    const float shear = std::sqrt(obliqueKx * obliqueKx + obliqueKy * obliqueKy);
    if (shear > obliqueMaxShear) {
      obliqueKx *= obliqueMaxShear / shear;
      obliqueKy *= obliqueMaxShear / shear;
    }
    Vec4 farCenter = Transform(invProj, Vec4(0.0f, 0.0f, 1.0f, 1.0f));
    const float viewForwardSign = farCenter.z * farCenter.w >= 0.0f ? 1.0f : -1.0f;
    const Vec4 eye = Transform(invView, Vec4(0.0f, 0.0f, 0.0f, 1.0f));
    const Vec4 forward = Normalize3(Transform(invView, Vec4(0.0f, 0.0f, viewForwardSign, 0.0f)));
    const bool hintFresh = m_groundHintSerial != 0u && camera.frameSerial >= m_groundHintSerial &&
        camera.frameSerial - m_groundHintSerial <= kGroundHintMaxAge;
    const float target = hintFresh ? m_groundHint : eye.z + forward.z * obliqueTargetDistance;
    if (std::isfinite(target) && (!m_obliqueZ0Valid || std::abs(target - m_obliqueZ0) > 48.0f)) {
      m_obliqueZ0 = std::round(target / 16.0f) * 16.0f;
      m_obliqueZ0Valid = true;
      out.events.obliqueZ0Changed = true;
      out.events.obliqueZ0FromDepth = hintFresh;
    }
  }
  out.oblique = oblique;
  out.obliqueZ0 = m_obliqueZ0;
  out.obliqueKx = obliqueKx;
  out.obliqueKy = obliqueKy;

  for (std::uint32_t c = 0; c < cascadeCount; c++) {
    const float splitNear = splits[c];
    const float splitFar = splits[c + 1];

    std::array<Vec4, 8> viewCorners = {};
    std::array<Vec4, 8> worldCorners = {};
    for (std::uint32_t i = 0; i < 4; i++) {
      Vec4 v = Transform(invProj, ndcCorners[i]);
      const float invW = (std::abs(v.w) > (std::numeric_limits<float>::min)()) ? 1.0f / v.w : 1.0f;
      v.x *= invW;
      v.y *= invW;
      v.z *= invW;
      const float zFarSigned = v.z;
      const float zFarAbs = std::abs(zFarSigned);
      if (zFarAbs <= (std::numeric_limits<float>::min)()) {
        out.cascadeCount = 0;
        return out;
      }
      const float zSign = (zFarSigned >= 0.0f) ? 1.0f : -1.0f;
      const float sNear = splitNear / zFarAbs;
      const float sFar = splitFar / zFarAbs;
      Vec4 viewNear = Vec4(v.x * sNear, v.y * sNear, zSign * splitNear, 1.0f);
      Vec4 viewFar = Vec4(v.x * sFar, v.y * sFar, zSign * splitFar, 1.0f);
      viewCorners[i + 0] = viewNear;
      viewCorners[i + 4] = viewFar;
      worldCorners[i + 0] = Transform(invView, viewNear);
      worldCorners[i + 4] = Transform(invView, viewFar);
    }

    Vec4 centerAvg = Vec4(0.0f);
    for (const auto& p : worldCorners) {
      centerAvg.x += p.x;
      centerAvg.y += p.y;
      centerAvg.z += p.z;
    }
    centerAvg.x *= (1.0f / 8.0f);
    centerAvg.y *= (1.0f / 8.0f);
    centerAvg.z *= (1.0f / 8.0f);
    centerAvg.w = 1.0f;

    Vec4 centerView = Vec4(0.0f);
    for (const auto& p : viewCorners) {
      centerView.x += p.x;
      centerView.y += p.y;
      centerView.z += p.z;
    }
    centerView.x *= (1.0f / 8.0f);
    centerView.y *= (1.0f / 8.0f);
    centerView.z *= (1.0f / 8.0f);
    centerView.w = 1.0f;

    float radius3d = 0.0f;
    for (const auto& p : viewCorners) {
      const Vec4 d = Vec4(p.x - centerView.x, p.y - centerView.y, p.z - centerView.z, 0.0f);
      radius3d = (std::max)(radius3d, std::sqrt((std::max)(Dot3(d, d), 0.0f)));
    }
    radius3d = (std::max)(radius3d, 1.0f);

    Vec4 center = config.fitMode != CsmFitMode::TightAabb ? Transform(invView, centerView) : centerAvg;
    center.w = 1.0f;
    float tightHalfExtent = 0.0f;
    if (config.fitMode == CsmFitMode::TightAabb) {
      float minX = (std::numeric_limits<float>::max)();
      float minY = (std::numeric_limits<float>::max)();
      float maxX = (std::numeric_limits<float>::lowest)();
      float maxY = (std::numeric_limits<float>::lowest)();
      for (const auto& p : worldCorners) {
        const float x = Dot3(p, r);
        const float y = Dot3(p, u);
        minX = (std::min)(minX, x);
        minY = (std::min)(minY, y);
        maxX = (std::max)(maxX, x);
        maxY = (std::max)(maxY, y);
      }
      const float cx = 0.5f * (minX + maxX);
      const float cy = 0.5f * (minY + maxY);
      const float halfX = 0.5f * (maxX - minX);
      const float halfY = 0.5f * (maxY - minY);
      tightHalfExtent = (std::max)(halfX, halfY);
      const float cz = Dot3(centerAvg, f);
      center = Vec4(r.x * cx + u.x * cy + f.x * cz, r.y * cx + u.y * cy + f.y * cz,
                    r.z * cx + u.z * cy + f.z * cz, 1.0f);
    }

    constexpr float kTightAabbFallbackRatio = 3.0f;
    float radius = radius3d;
    if (config.fitMode == CsmFitMode::TightAabb && tightHalfExtent <= radius3d * kTightAabbFallbackRatio)
      radius = (std::max)(tightHalfExtent, 1.0f);

    const std::uint32_t shadowResU = (std::max)(config.shadowResolution, 1u);
    const float shadowRes = float(shadowResU);

    float radiusPadded = radius;
    if (config.fitMode != CsmFitMode::TightAabb) {
      const float step = 16.0f;
      radiusPadded = std::ceil(radiusPadded / step) * step;
    } else {
      const float step = 8.0f;
      radiusPadded = std::ceil(radiusPadded / step) * step;
    }

    if (oblique) {
      const float R = radiusPadded;
      const float needX = R * std::sqrt(1.0f + obliqueKx * obliqueKx);
      const float needY = R * std::sqrt(1.0f + obliqueKy * obliqueKy);
      float& haveX = m_obliqueExtent[2u * c + 0u];
      float& haveY = m_obliqueExtent[2u * c + 1u];
      const float oldX = haveX, oldY = haveY;
      if (!(haveX >= needX) || haveX * 0.75f > needX)
        haveX = std::ceil(needX * 1.1f / 64.0f) * 64.0f;
      if (!(haveY >= needY) || haveY * 0.75f > needY)
        haveY = std::ceil(needY * 1.1f / 64.0f) * 64.0f;
      if (haveX != oldX || haveY != oldY)
        out.events.obliqueExtentChangedMask |= 1u << c;
      const float extentX = haveX + 2.0f * haveX / shadowRes;
      const float extentY = haveY + 2.0f * haveY / shadowRes;
      const double texelX = 2.0 * double(extentX) / double(shadowRes);
      const double texelY = 2.0 * double(extentY) / double(shadowRes);
      const double z0 = double(m_obliqueZ0);
      double centerX = double(center.x) + (z0 - double(center.z)) * double(obliqueKx);
      double centerY = double(center.y) + (z0 - double(center.z)) * double(obliqueKy);
      centerX = std::round(centerX / texelX) * texelX;
      centerY = std::round(centerY / texelY) * texelY;

      const float depthMarginO = (std::max)(config.depthRangeMargin, 0.0f);
      const float extensionO = c >= 2u ? (std::max)(config.farCasterDepthExtension, 0.0f)
                                       : (std::max)(config.farCasterDepthExtension * 0.5f, 0.0f);
      const float reach = (std::max)(radius3d, R) + depthMarginO;
      const float zTop = std::ceil((center.z + reach + extensionO) / 64.0f) * 64.0f;
      const float zBottom = std::floor((center.z - reach) / 64.0f) * 64.0f;

      Mat4 lightView;
      lightView[0] = Vec4(1.0f, 0.0f, 0.0f, 0.0f);
      lightView[1] = Vec4(0.0f, -1.0f, 0.0f, 0.0f);
      lightView[2] = Vec4(-obliqueKx, obliqueKy, -1.0f, 0.0f);
      lightView[3] = Vec4(float(z0 * double(obliqueKx) - centerX), float(centerY - z0 * double(obliqueKy)), zTop, 1.0f);
      const Mat4 lightProj = OrthoOffCenterLH(-extentX, extentX, -extentY, extentY, 0.0f,
                                              (std::max)(zTop - zBottom, 1.0f));
      out.cascades[c].lightViewProj = Multiply(lightProj, lightView);
      out.cascades[c].splitNear = splitNear;
      out.cascades[c].splitFar = splitFar;
      out.cascades[c].snappedCenterLightSpace = Vec4(float(centerX), float(centerY), float(z0), 1.0f);
      out.cascades[c].texelSize = float((std::max)(texelX, texelY));
      continue;
    }

    float texelSize = (2.0f * radiusPadded) / shadowRes;
    const bool doSnap = (config.stableSnap > 0.5f) && (texelSize > 1e-6f);
    if (doSnap) {
      radiusPadded = radiusPadded + texelSize;
      texelSize = (2.0f * radiusPadded) / shadowRes;
    }
    radius = radiusPadded;

    const auto projectCenter = [](const Vec4& p, const Vec4& axis) {
      return double(p.x) * double(axis.x) + double(p.y) * double(axis.y) + double(p.z) * double(axis.z);
    };
    double lightCenterX = projectCenter(center, r);
    double lightCenterY = projectCenter(center, u);
    const double lightCenterZ = projectCenter(center, f);
    if (doSnap) {
      const double texelSizeD = double(texelSize);
      const double invTexel = 1.0 / texelSizeD;
      lightCenterX = std::round(lightCenterX * invTexel) * texelSizeD;
      lightCenterY = std::round(lightCenterY * invTexel) * texelSizeD;
    }

    const float depthMargin = (std::max)(config.depthRangeMargin, 0.0f);
    const float depthRadius = (std::max)(radius3d, radius);
    const float baseLightDistance = depthRadius + depthMargin;
    const float farCasterDepthExtension = c >= 2u ? (std::max)(config.farCasterDepthExtension, 0.0f)
                                                  : (std::max)(config.farCasterDepthExtension * 0.5f, 0.0f);
    const float lightDistance = baseLightDistance + farCasterDepthExtension;

    Mat4 lightView;
    lightView[0] = Vec4(r.x, u.x, f.x, 0.0f);
    lightView[1] = Vec4(r.y, u.y, f.y, 0.0f);
    lightView[2] = Vec4(r.z, u.z, f.z, 0.0f);
    lightView[3] = Vec4(float(-lightCenterX), float(-lightCenterY), float(double(lightDistance) - lightCenterZ), 1.0f);

    const float minZ = 0.0f;
    const float maxZ = (std::max)(2.0f * baseLightDistance + farCasterDepthExtension, 1.0f);
    const float halfExtent = radius;
    const Mat4 lightProj = OrthoOffCenterLH(-halfExtent, halfExtent, -halfExtent, halfExtent, minZ, maxZ);

    out.cascades[c].lightViewProj = Multiply(lightProj, lightView);
    out.cascades[c].splitNear = splitNear;
    out.cascades[c].splitFar = splitFar;
    out.cascades[c].snappedCenterLightSpace =
        Vec4(float(lightCenterX), float(lightCenterY), float(lightCenterZ), 1.0f);
    out.cascades[c].texelSize = texelSize;
  }

  return out;
}

} // namespace war3_lighting
