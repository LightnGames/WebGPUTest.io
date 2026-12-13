// マテリアル
#pragma once
#include "core/math.h"
#include "core/types.h"

// shaders/common.wgsl の Material とメモリ配置を合わせること
struct Material {
  float3 color;  // リニア RGB
  f32 roughness;
  f32 metallic;
  f32 checker;  // UV 1 あたりの市松模様の数。0 なら模様なし
  f32 padding[2];
};
static_assert(sizeof(Material) == 32);
