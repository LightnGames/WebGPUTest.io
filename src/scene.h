// 描画するシーン。シーンファイルに書かれたモデルとマテリアルを読み込んで組み立てる
#pragma once
#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "core/math.h"
#include "core/types.h"
#include "material.h"
#include "material_loader.h"
#include "mesh.h"
#include "obj_loader.h"
#include "scene_loader.h"

// shaders/common.wgsl の Instance とメモリ配置を合わせること
struct Instance {
  float4x4 model;
  u32 firstIndex;
  u32 material;
  u32 padding[2];
};
static_assert(sizeof(Instance) == 80);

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

  // 失敗したら理由を stderr に出して false を返す
  bool Load(const char* path) {
    std::vector<SceneObject> objects;
    if (!SceneLoader::Load(path, objects)) return false;
    if (objects.empty() || objects.size() > kMaxInstances) {
      fprintf(stderr, "%s: 物体の数は 1 から %u 個までです\n", path, kMaxInstances);
      return false;
    }

    // 同じモデルの物体が連続するように、モデルごとにまとめて追加する
    std::vector<std::string> models, materialNames;
    for (const SceneObject& object : objects) AddUnique(models, object.model);
    for (const std::string& model : models) {
      if (!AddMesh(model)) return false;
      MeshDraw& draw = draws.back();
      for (const SceneObject& object : objects) {
        if (object.model != model) continue;
        const u32 material = AddUnique(materialNames, object.material);
        if (material == materials.size() && !AddMaterial(object.material)) return false;
        instances.push_back({.firstIndex = draw.firstIndex, .material = material});
        placements_.push_back({object.position, object.rotate});
        ++draw.instanceCount;
      }
    }
    Animate(0);
    return true;
  }

  void Animate(f32 time) {
    for (size_t i = 0; i < instances.size(); ++i) {
      const auto& [position, rotate] = placements_[i];
      // 場所ごとに向きをずらし、全体が同じ動きに見えないようにする
      const f32 phase = position.x * 0.291667f + position.z * 0.541667f + 14.0f;
      instances[i].model = rotate ? RotateTranslate(time * 0.6f + phase,
                                                    time * 0.4f + phase, position)
                                  : RotateTranslate(0, 0, position);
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
  // Visibility Buffer の ID に入る数 (shaders/common.wgsl の TRIANGLE_BITS を参照)
  static constexpr u32 kMaxTriangles = 1u << 18;
  static constexpr u32 kMaxInstances = (1u << 14) - 1;

  struct Placement {
    float3 position;
    bool rotate;
  };
  std::vector<Placement> placements_;  // instances と同じ順番

  // names にある name の番号を返す。なければ末尾に追加する
  static u32 AddUnique(std::vector<std::string>& names, const std::string& name) {
    const size_t index = std::find(names.begin(), names.end(), name) - names.begin();
    if (index == names.size()) names.push_back(name);
    return static_cast<u32>(index);
  }

  bool AddMaterial(const std::string& name) {
    Material material;
    if (!MaterialLoader::Load(("assets/" + name + ".mat").c_str(), material)) return false;
    materials.push_back(material);
    return true;
  }

  // 全メッシュの頂点と番号を 1 つのバッファにまとめる
  bool AddMesh(const std::string& name) {
    const std::string path = "assets/" + name;
    Mesh mesh;
    if (!ObjLoader::Load(path.c_str(), mesh)) return false;
    if (mesh.indices.size() / 3 > kMaxTriangles) {
      fprintf(stderr, "%s: 三角形は %u 個までです\n", path.c_str(), kMaxTriangles);
      return false;
    }

    const u32 firstVertex = static_cast<u32>(vertices.size());
    draws.push_back({.firstIndex = static_cast<u32>(indices.size()),
                     .indexCount = static_cast<u32>(mesh.indices.size()),
                     .firstInstance = static_cast<u32>(instances.size()),
                     .instanceCount = 0,
                     .vertexCount = static_cast<u32>(mesh.vertices.size())});
    vertices.insert(vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
    for (const u32 index : mesh.indices) indices.push_back(firstVertex + index);
    return true;
  }
};
