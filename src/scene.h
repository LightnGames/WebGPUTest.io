// デモ用のシーン: 床と、格子状に並んで回転する球・トーラス・立方体
#pragma once
#include <utility>
#include <vector>

#include "math.h"
#include "mesh.h"
#include "obj_loader.h"
#include "types.h"

// 以下 2 つの構造体は shaders/common.wgsl とメモリ配置を合わせること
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
static_assert(sizeof(Instance) == 80 && sizeof(Material) == 32);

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

  // モデルを読み込んでシーンを組み立てる。読み込めなければ false
  bool Load() {
    materials = {
        {{0.55f, 0.55f, 0.58f}, 0.8f, 0.0f, 1.0f},  // 床
        {{0.80f, 0.06f, 0.04f}, 0.4f, 0.0f, 4.0f},
        {{0.04f, 0.20f, 0.75f}, 0.3f, 0.0f, 0.0f},
        {{1.00f, 0.71f, 0.29f}, 0.25f, 1.0f, 0.0f},  // 金
        {{0.08f, 0.50f, 0.14f}, 0.6f, 0.0f, 8.0f},
        {{0.95f, 0.93f, 0.88f}, 0.2f, 1.0f, 0.0f},  // 銀
    };

    AddMesh(GroundMesh(), {{.model = RotateTranslate(0, 0, {0, 0, 0}), .material = 0}});

    const char* const models[] = {"assets/sphere.obj", "assets/torus.obj", "assets/cube.obj"};
    for (u32 shape = 0; shape < std::size(models); ++shape) {
      Mesh mesh;
      if (!ObjLoader::Load(models[shape], mesh)) return false;

      std::vector<Instance> meshInstances;
      for (u32 cell = 0; cell < kGridSize * kGridSize; ++cell) {
        if ((cell % kGridSize + cell / kGridSize * 2) % std::size(models) != shape) continue;
        cells_.push_back(cell);
        const u32 hash = cell * 2654435761u >> 16;
        meshInstances.push_back(
            {.material = 1 + hash % static_cast<u32>(materials.size() - 1)});
      }
      AddMesh(mesh, std::move(meshInstances));
    }
    Animate(0);
    return true;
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

  static Mesh GroundMesh() {
    constexpr f32 kSize = 100.0f;
    constexpr float3 kUp{0, 1, 0};
    return {.vertices = {{{-kSize, 0, -kSize}, 0, kUp, 0},
                         {{kSize, 0, -kSize}, kSize, kUp, 0},
                         {{kSize, 0, kSize}, kSize, kUp, kSize},
                         {{-kSize, 0, kSize}, 0, kUp, kSize}},
            .indices = {0, 2, 1, 0, 3, 2}};
  }

  // 全メッシュの頂点と番号を 1 つのバッファにまとめる
  void AddMesh(const Mesh& mesh, std::vector<Instance> meshInstances) {
    const u32 firstVertex = static_cast<u32>(vertices.size());
    const u32 firstIndex = static_cast<u32>(indices.size());
    draws.push_back({.firstIndex = firstIndex,
                     .indexCount = static_cast<u32>(mesh.indices.size()),
                     .firstInstance = static_cast<u32>(instances.size()),
                     .instanceCount = static_cast<u32>(meshInstances.size()),
                     .vertexCount = static_cast<u32>(mesh.vertices.size())});

    vertices.insert(vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
    for (const u32 index : mesh.indices) indices.push_back(firstVertex + index);
    for (Instance& instance : meshInstances) {
      instance.firstIndex = firstIndex;
      instances.push_back(instance);
    }
  }
};
