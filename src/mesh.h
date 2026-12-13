// 頂点とメッシュ
#pragma once
#include <vector>

#include "core/math.h"
#include "core/types.h"

// shaders/common.wgsl の Vertex とメモリ配置を合わせること
struct Vertex {
  float3 position;
  f32 u;
  float3 normal;
  f32 v;
};
static_assert(sizeof(Vertex) == 32);

// 三角形リスト。表面は反時計回り (CCW)
struct Mesh {
  std::vector<Vertex> vertices;
  std::vector<u32> indices;
};
