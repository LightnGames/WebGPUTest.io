// 描画に必要な最小限のベクトルと行列 (列優先、右手系)
#pragma once
#include <cmath>

struct Vec3 {
  float x, y, z;
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(Vec3 a, Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 Normalize(Vec3 a) { return a * (1.0f / std::sqrt(Dot(a, a))); }

struct Mat4 {
  float m[16];  // m[列 * 4 + 行]
};

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
  Mat4 r{};
  for (int c = 0; c < 4; ++c)
    for (int row = 0; row < 4; ++row)
      for (int k = 0; k < 4; ++k) r.m[c * 4 + row] += a.m[k * 4 + row] * b.m[c * 4 + k];
  return r;
}

// Y 軸回転のあと X 軸回転、最後に平行移動
inline Mat4 RotateTranslate(float yaw, float pitch, Vec3 t) {
  const float cy = std::cos(yaw), sy = std::sin(yaw);
  const float cp = std::cos(pitch), sp = std::sin(pitch);
  return {{cy, sp * sy, -cp * sy, 0,  //
           0, cp, sp, 0,              //
           sy, -sp * cy, cp * cy, 0,  //
           t.x, t.y, t.z, 1}};
}

inline Mat4 LookAt(Vec3 eye, Vec3 at) {
  const Vec3 z = Normalize(eye - at);
  const Vec3 x = Normalize(Cross({0, 1, 0}, z));
  const Vec3 y = Cross(z, x);
  return {{x.x, y.x, z.x, 0,  //
           x.y, y.y, z.y, 0,  //
           x.z, y.z, z.z, 0,  //
           -Dot(x, eye), -Dot(y, eye), -Dot(z, eye), 1}};
}

// 無限遠の reverse-Z (near = 1, 無限遠 = 0)
inline Mat4 Perspective(float fovY, float aspect, float zNear) {
  const float f = 1.0f / std::tan(fovY * 0.5f);
  return {{f / aspect, 0, 0, 0,  //
           0, f, 0, 0,           //
           0, 0, 0, -1,          //
           0, 0, zNear, 0}};
}
