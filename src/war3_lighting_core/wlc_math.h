// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 CallDisaster
// Audastra may use this file under LICENSE-AUDASTRA.md.
#pragma once

// The small vector and matrix types of the lighting core.
//
// The layout is four floats per vector and four vectors per matrix, so the
// WarVK host can copy its matrices in with memcpy. A matrix holds the four
// rows of a D3D row-vector matrix (p' = p * M, translation in row 3).
//
// Every operation keeps the order of its float additions fixed, because the
// core's results must be bit-identical to WarVK's own code for the same
// inputs (tests/wlc_equality_test.cpp):
// - Transform(m, v) = (m[0]*v.x + m[1]*v.y) + (m[2]*v.z + m[3]*v.w),
// - Multiply(a, b)[i] = ((a[0]*b[i].x + a[1]*b[i].y) + a[2]*b[i].z) + a[3]*b[i].w.
// Build with value-safe float settings (MSVC /fp:precise, clang/gcc
// -ffp-contract=off) so no step is fused.

#include <cstddef>

namespace war3_lighting {

struct Vec4 {
  float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;

  constexpr Vec4() = default;
  constexpr Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
  constexpr explicit Vec4(float s) : x(s), y(s), z(s), w(s) {}

  float& operator[](std::size_t i) { return i == 0 ? x : i == 1 ? y : i == 2 ? z : w; }
  float operator[](std::size_t i) const { return i == 0 ? x : i == 1 ? y : i == 2 ? z : w; }
};

inline Vec4 operator+(const Vec4& a, const Vec4& b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
inline Vec4 operator-(const Vec4& a, const Vec4& b) { return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; }
inline Vec4 operator*(const Vec4& a, const Vec4& b) { return {a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w}; }
inline Vec4 operator*(const Vec4& a, float s) { return {a.x * s, a.y * s, a.z * s, a.w * s}; }

struct Mat4 {
  Vec4 row[4] = {Vec4(1, 0, 0, 0), Vec4(0, 1, 0, 0), Vec4(0, 0, 1, 0), Vec4(0, 0, 0, 1)};

  Vec4& operator[](std::size_t i) { return row[i]; }
  const Vec4& operator[](std::size_t i) const { return row[i]; }
};

static_assert(sizeof(Vec4) == 16 && sizeof(Mat4) == 64, "matrices are copied in with memcpy");

// v * M for a row vector v (see the order above).
inline Vec4 Transform(const Mat4& m, const Vec4& v) {
  const Vec4 add0 = m[0] * v.x + m[1] * v.y;
  const Vec4 add1 = m[2] * v.z + m[3] * v.w;
  return add0 + add1;
}

// The product whose row i is b[i] carried through a: for row vectors,
// p * Multiply(a, b) = (p * b) * a. CSM writes it lightProj x lightView.
inline Mat4 Multiply(const Mat4& a, const Mat4& b) {
  Mat4 result;
  for (std::size_t i = 0; i < 4; ++i)
    result[i] = a[0] * b[i].x + a[1] * b[i].y + a[2] * b[i].z + a[3] * b[i].w;
  return result;
}

} // namespace war3_lighting
