// デモ用のシーン: 床と、格子状に並んで回転する球・トーラス・立方体
#pragma once
#include <utility>
#include <vector>

#include "math.h"
#include "types.h"

// 以下 3 つの構造体は shaders/common.wgsl とメモリ配置を合わせること
struct Vertex {
  float3 position;
  f32 u;
  float3 normal;
  f32 v;
};
struct Instance {
  float4x4 model;
  u32 firstIndex;
  u32 material;
  u32 padding[2];
};
struct Material {
  float3 color;
  f32 roughness;
  f32 metallic;
  f32 checker;  // UV 1 あたりの市松模様の数。0 なら模様なし
  f32 padding[2];
};
static_assert(sizeof(Vertex) == 32 && sizeof(Instance) == 80 && sizeof(Material) == 32);

// 同じメッシュのインスタンスは連続しているので、メッシュごとに 1 回の Draw で描ける
struct MeshDraw {
  u32 firstIndex, indexCount;
  u32 firstInstance, instanceCount;
  u32 vertexCount;  // 共有頂点を 1 つと数えたメッシュの頂点数
};

// 1 フレームに描く量
struct SceneStats {
  u32 vertices, triangles, instances;
};

struct Scene {
  std::vector<Vertex> vertices;
  std::vector<u32> indices;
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
    constexpr f32 kGround = 100.0f;
    AddGrid(1, 1, [](f32 u, f32 v) {
      return Vertex{{(u * 2 - 1) * kGround, 0, (v * 2 - 1) * kGround}, u * kGround,
                    {0, 1, 0}, v * kGround};
    });
    instances.push_back({.model = RotateTranslate(0, 0, {0, 0, 0}), .material = 0});
    EndMesh();

    constexpr f32 kTau = 6.2831853f;
    for (u32 shape = 0; shape < 3; ++shape) {
      BeginMesh();
      if (shape == 0) {  // 球
        AddGrid(48, 24, [](f32 u, f32 v) {
          const f32 a = u * kTau, b = v * kTau * 0.5f;
          const float3 n{std::sin(b) * std::cos(a), std::cos(b), std::sin(b) * std::sin(a)};
          return Vertex{n * 0.8f, u * 2, n, v};
        });
      } else if (shape == 1) {  // トーラス
        AddGrid(64, 24, [](f32 u, f32 v) {
          const f32 a = u * kTau, b = v * kTau;
          const float3 dir{std::cos(a), std::sin(a), 0};
          const float3 n = dir * std::cos(b) + float3{0, 0, std::sin(b)};
          return Vertex{dir * 0.6f + n * 0.25f, u * 3, n, v};
        });
      } else {  // 立方体
        const float3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        for (i32 face = 0; face < 6; ++face) {
          const float3 n = axes[face / 2] * (face % 2 ? -1.0f : 1.0f);
          const float3 s = axes[(face / 2 + 1) % 3], t = axes[(face / 2 + 2) % 3];
          AddGrid(1, 1, [=](f32 u, f32 v) {
            return Vertex{(n + s * (u * 2 - 1) + t * (v * 2 - 1)) * 0.55f, u, n, v};
          });
        }
      }
      for (u32 cell = 0; cell < kGridSize * kGridSize; ++cell) {
        if ((cell % kGridSize + cell / kGridSize * 2) % 3 != shape) continue;
        cells_.push_back(cell);
        const u32 hash = cell * 2654435761u >> 16;
        instances.push_back(
            {.material = 1 + hash % static_cast<u32>(materials.size() - 1)});
      }
      EndMesh();
    }
    Animate(0);
  }

  void Animate(f32 time) {
    for (size_t i = 0; i < cells_.size(); ++i) {
      const f32 x = static_cast<f32>(cells_[i] % kGridSize);
      const f32 z = static_cast<f32>(cells_[i] / kGridSize);
      const f32 center = (kGridSize - 1) * 0.5f;
      const f32 phase = x * 0.7f + z * 1.3f;
      instances[i + 1].model =  // 0 番は動かない床
          RotateTranslate(time * 0.6f + phase, time * 0.4f + phase,
                          {(x - center) * 2.4f, 1.1f, (z - center) * 2.4f});
    }
  }

  SceneStats Stats() const {
    SceneStats stats{};
    for (const MeshDraw& d : draws) {
      stats.vertices += d.vertexCount * d.instanceCount;
      stats.triangles += d.indexCount / 3 * d.instanceCount;
      stats.instances += d.instanceCount;
    }
    return stats;
  }

 private:
  static constexpr u32 kGridSize = 15;
  std::vector<u32> cells_;
  size_t firstVertex_ = 0;  // 作成中のメッシュの最初の頂点

  void BeginMesh() {
    draws.push_back({static_cast<u32>(indices.size()), 0,
                     static_cast<u32>(instances.size()), 0, 0});
    firstVertex_ = vertices.size();
  }
  void EndMesh() {
    MeshDraw& d = draws.back();
    d.indexCount = static_cast<u32>(indices.size()) - d.firstIndex;
    d.instanceCount = static_cast<u32>(instances.size()) - d.firstInstance;
    d.vertexCount = static_cast<u32>(vertices.size() - firstVertex_);
    for (u32 i = 0; i < d.instanceCount; ++i)
      instances[d.firstInstance + i].firstIndex = d.firstIndex;
  }

  // [0,1]^2 のパラメータ曲面を格子状に分割して追加する
  template <typename F>
  void AddGrid(i32 nu, i32 nv, F surface) {
    const u32 base = static_cast<u32>(vertices.size());
    for (i32 v = 0; v <= nv; ++v)
      for (i32 u = 0; u <= nu; ++u)
        vertices.push_back(surface(static_cast<f32>(u) / nu, static_cast<f32>(v) / nv));
    for (i32 v = 0; v < nv; ++v)
      for (i32 u = 0; u < nu; ++u) {
        const u32 i = base + v * (nu + 1) + u;
        AddTriangle(i, i + 1, i + nu + 2);
        AddTriangle(i, i + nu + 2, i + nu + 1);
      }
  }
  // 法線の向きに合わせて CCW に揃え、球の極などで潰れた三角形は捨てる
  void AddTriangle(u32 a, u32 b, u32 c) {
    const float3 p = vertices[a].position;
    const float3 n = Cross(vertices[b].position - p, vertices[c].position - p);
    if (Dot(n, n) < 1e-12f) return;
    const float3 average = vertices[a].normal + vertices[b].normal + vertices[c].normal;
    if (Dot(n, average) < 0) std::swap(b, c);
    indices.insert(indices.end(), {a, b, c});
  }
};
