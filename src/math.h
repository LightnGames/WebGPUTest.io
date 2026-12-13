// 描画に必要な最小限のベクトルと行列 (列優先、右手系)
#pragma once
#include <cmath>

#include "types.h"

struct float3 {
  f32 x, y, z;
};

inline float3 operator+(float3 a, float3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline float3 operator-(float3 a, float3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline float3 operator*(float3 a, f32 s) { return {a.x * s, a.y * s, a.z * s}; }
inline f32 Dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float3 Cross(float3 a, float3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float3 Normalize(float3 a) { return a * (1.0f / std::sqrt(Dot(a, a))); }

struct float4x4 {
  f32 m[16];  // m[列 * 4 + 行]
};

inline float4x4 operator*(const float4x4& a, const float4x4& b) {
  float4x4 r{};
  for (i32 c = 0; c < 4; ++c)
    for (i32 row = 0; row < 4; ++row)
      for (i32 k = 0; k < 4; ++k) r.m[c * 4 + row] += a.m[k * 4 + row] * b.m[c * 4 + k];
  return r;
}

// Y 軸回転のあと X 軸回転、最後に平行移動
inline float4x4 RotateTranslate(f32 yaw, f32 pitch, float3 t) {
  const f32 cy = std::cos(yaw), sy = std::sin(yaw);
  const f32 cp = std::cos(pitch), sp = std::sin(pitch);
  return {{cy, sp * sy, -cp * sy, 0,  //
           0, cp, sp, 0,              //
           sy, -sp * cy, cp * cy, 0,  //
           t.x, t.y, t.z, 1}};
}

inline float4x4 LookAt(float3 eye, float3 at) {
  const float3 z = Normalize(eye - at);
  const float3 x = Normalize(Cross({0, 1, 0}, z));
  const float3 y = Cross(z, x);
  return {{x.x, y.x, z.x, 0,  //
           x.y, y.y, z.y, 0,  //
           x.z, y.z, z.z, 0,  //
           -Dot(x, eye), -Dot(y, eye), -Dot(z, eye), 1}};
}

// 無限遠の reverse-Z (near = 1, 無限遠 = 0)
inline float4x4 Perspective(f32 fovY, f32 aspect, f32 zNear) {
  const f32 f = 1.0f / std::tan(fovY * 0.5f);
  return {{f / aspect, 0, 0, 0,  //
           0, f, 0, 0,           //
           0, 0, 0, -1,          //
           0, 0, zNear, 0}};
}
