// シーンファイル (.scene) の読み込み
#pragma once
#include <string>
#include <vector>

#include "core/math.h"
#include "core/yaml.h"

// シーンに置く物体 1 つ
struct SceneObject {
  std::string model;     // 3D モデルのファイル名
  std::string material;  // マテリアル名 (拡張子なし)
  float3 position;
  bool rotate = true;
};

// .scene は YAML の配列で書く (使える範囲は core/yaml.h を参照)
//
//   - model: sphere.obj
//     material: red
//     position: [0.0, 1.1, 0.0]
//     rotate: false             (省略すると true)
class SceneLoader {
 public:
  // 失敗したら理由を stderr に出して false を返す
  static bool Load(const char* path, std::vector<SceneObject>& objects) {
    std::vector<YamlMap> list;
    if (!YamlMap::LoadList(path, list)) return false;

    objects.clear();
    for (const YamlMap& yaml : list) {
      SceneObject object;
      if (!yaml.CheckKeys({"model", "material", "position", "rotate"}) ||
          !yaml.Read("model", object.model) || !yaml.Read("material", object.material) ||
          !yaml.Read("position", object.position) ||
          !yaml.ReadOptional("rotate", object.rotate))
        return false;
      objects.push_back(object);
    }
    return true;
  }
};
