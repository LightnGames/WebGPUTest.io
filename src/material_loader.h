// マテリアルファイル (.mat) の読み込み
#pragma once
#include <initializer_list>

#include "core/types.h"
#include "core/yaml.h"
#include "material.h"

// .mat は YAML で書く (使える範囲は core/yaml.h を参照)
//
//   color: [1.0, 0.71, 0.29]
//   roughness: 0.25
//   metallic: 1.0
//   checker: 0               (省略すると 0)
class MaterialLoader {
 public:
  // 失敗したら理由を stderr に出して false を返す
  static bool Load(const char* path, Material& material) {
    YamlMap yaml;
    material = {};
    if (!YamlMap::LoadMap(path, yaml) ||
        !yaml.CheckKeys({"color", "roughness", "metallic", "checker"}) ||
        !yaml.Read("color", material.color) || !yaml.Read("roughness", material.roughness) ||
        !yaml.Read("metallic", material.metallic) ||
        !yaml.ReadOptional("checker", material.checker))
      return false;

    for (const f32 value : {material.color.x, material.color.y, material.color.z})
      if (!IsRatio(value)) return yaml.Fail("color", "0 から 1 の範囲ではありません");
    if (!IsRatio(material.roughness))
      return yaml.Fail("roughness", "0 から 1 の範囲ではありません");
    if (!IsRatio(material.metallic))
      return yaml.Fail("metallic", "0 から 1 の範囲ではありません");
    if (material.checker < 0) return yaml.Fail("checker", "負の値は使えません");
    return true;
  }

 private:
  static bool IsRatio(f32 value) { return value >= 0 && value <= 1; }
};
