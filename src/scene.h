// デモ用のシーン: 床と、格子状に並んで回転する球・トーラス・立方体
#pragma once
#include <cstdint>
#include <utility>
#include <vector>

#include "math.h"

// 以下 3 つの構造体は shaders/common.wgsl とメモリ配置を合わせること
struct Vertex {
  Vec3 position;
  float u;
  Vec3 normal;
  float v;
};
struct Instance {
  Mat4 model;
  uint32_t firstIndex;
  uint32_t material;
  uint32_t padding[2];
};
struct Material {
  Vec3 color;
  float roughness;
  float metallic;
  float checker;  // UV 1 あたりの市松模様の数。0 なら模様なし
  float padding[2];
};
static_assert(sizeof(Vertex) == 32 && sizeof(Instance) == 80 && sizeof(Material) == 32);

// 同じメッシュのインスタンスは連続しているので、メッシュごとに 1 回の Draw で描ける
struct MeshDraw {
  uint32_t firstIndex, indexCount;
  uint32_t firstInstance, instanceCount;
};

struct Scene {
  std::vector<Vertex> vertices;
  std::vector<uint32_t> indices;
  std::vector<Instance> instances;
  std::vector<Material> materials;
  std::vector<MeshDraw> draws;

  Scene() {
    materials = {
        {{0.55f, 0.55f, 0.58f}, 0.8f, 0.0f, 1.0f},  // 床
        {{0.80f, 0.06f, 0.04f}, 0.4f, 0.0f, 4.0f},
        {{0.04f, 0.20f, 0.75f}, 0.3f, 0.0f, 0.0f},
        {{1.00f, 0.71f, 0.29f}, 0.25f, 1.0f, 0.0f},  // 金
        {{0.08f, 0.50f, 0.14f}, 0.6f, 0.0f, 8.0f},
        {{0.95f, 0.93f, 0.88f}, 0.2f, 1.0f, 0.0f},  // 銀
    };

    BeginMesh();
    constexpr float kGround = 100.0f;
    AddGrid(1, 1, [](float u, float v) {
      return Vertex{{(u * 2 - 1) * kGround, 0, (v * 2 - 1) * kGround}, u * kGround,
                    {0, 1, 0}, v * kGround};
    });
    instances.push_back({.model = RotateTranslate(0, 0, {0, 0, 0}), .material = 0});
    EndMesh();

    constexpr float kTau = 6.2831853f;
    for (uint32_t shape = 0; shape < 3; ++shape) {
      BeginMesh();
      if (shape == 0) {  // 球
        AddGrid(48, 24, [](float u, float v) {
          const float a = u * kTau, b = v * kTau * 0.5f;
          const Vec3 n{std::sin(b) * std::cos(a), std::cos(b), std::sin(b) * std::sin(a)};
          return Vertex{n * 0.8f, u * 2, n, v};
        });
      } else if (shape == 1) {  // トーラス
        AddGrid(64, 24, [](float u, float v) {
          const float a = u * kTau, b = v * kTau;
          const Vec3 dir{std::cos(a), std::sin(a), 0};
          const Vec3 n = dir * std::cos(b) + Vec3{0, 0, std::sin(b)};
          return Vertex{dir * 0.6f + n * 0.25f, u * 3, n, v};
        });
      } else {  // 立方体
        const Vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        for (int face = 0; face < 6; ++face) {
          const Vec3 n = axes[face / 2] * (face % 2 ? -1.0f : 1.0f);
          const Vec3 s = axes[(face / 2 + 1) % 3], t = axes[(face / 2 + 2) % 3];
          AddGrid(1, 1, [=](float u, float v) {
            return Vertex{(n + s * (u * 2 - 1) + t * (v * 2 - 1)) * 0.55f, u, n, v};
          });
        }
      }
      for (uint32_t cell = 0; cell < kGridSize * kGridSize; ++cell) {
        if ((cell % kGridSize + cell / kGridSize * 2) % 3 != shape) continue;
        cells_.push_back(cell);
        const uint32_t hash = cell * 2654435761u >> 16;
        instances.push_back(
            {.material = 1 + hash % static_cast<uint32_t>(materials.size() - 1)});
      }
      EndMesh();
    }
    Animate(0);
  }

  void Animate(float time) {
    for (size_t i = 0; i < cells_.size(); ++i) {
      const float x = static_cast<float>(cells_[i] % kGridSize);
      const float z = static_cast<float>(cells_[i] / kGridSize);
      const float center = (kGridSize - 1) * 0.5f;
      const float phase = x * 0.7f + z * 1.3f;
      instances[i + 1].model =  // 0 番は動かない床
          RotateTranslate(time * 0.6f + phase, time * 0.4f + phase,
                          {(x - center) * 2.4f, 1.1f, (z - center) * 2.4f});
    }
  }

 private:
  static constexpr uint32_t kGridSize = 15;
  std::vector<uint32_t> cells_;

  void BeginMesh() {
    draws.push_back({static_cast<uint32_t>(indices.size()), 0,
                     static_cast<uint32_t>(instances.size()), 0});
  }
  void EndMesh() {
    MeshDraw& d = draws.back();
    d.indexCount = static_cast<uint32_t>(indices.size()) - d.firstIndex;
    d.instanceCount = static_cast<uint32_t>(instances.size()) - d.firstInstance;
    for (uint32_t i = 0; i < d.instanceCount; ++i)
      instances[d.firstInstance + i].firstIndex = d.firstIndex;
  }

  // [0,1]^2 のパラメータ曲面を格子状に分割して追加する
  template <typename F>
  void AddGrid(int nu, int nv, F surface) {
    const uint32_t base = static_cast<uint32_t>(vertices.size());
    for (int v = 0; v <= nv; ++v)
      for (int u = 0; u <= nu; ++u)
        vertices.push_back(surface(static_cast<float>(u) / nu, static_cast<float>(v) / nv));
    for (int v = 0; v < nv; ++v)
      for (int u = 0; u < nu; ++u) {
        const uint32_t i = base + v * (nu + 1) + u;
        AddTriangle(i, i + 1, i + nu + 2);
        AddTriangle(i, i + nu + 2, i + nu + 1);
      }
  }
  // 法線の向きに合わせて CCW に揃え、球の極などで潰れた三角形は捨てる
  void AddTriangle(uint32_t a, uint32_t b, uint32_t c) {
    const Vec3 p = vertices[a].position;
    const Vec3 n = Cross(vertices[b].position - p, vertices[c].position - p);
    if (Dot(n, n) < 1e-12f) return;
    const Vec3 average = vertices[a].normal + vertices[b].normal + vertices[c].normal;
    if (Dot(n, average) < 0) std::swap(b, c);
    indices.insert(indices.end(), {a, b, c});
  }
};
