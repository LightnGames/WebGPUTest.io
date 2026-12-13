// 両パスで共有する定義。構造体は src/ の mesh.h、material.h、scene.h、main.cpp に対応する。

struct Frame {
  viewProj : mat4x4f,
  cameraPosition : vec3f,
  debugView : u32,
  resolution : vec2f,
};
struct Vertex {
  position : vec3f,
  u : f32,
  normal : vec3f,
  v : f32,
};
struct Instance {
  model : mat4x4f,
  firstIndex : u32,
  material : u32,
};
// vec4f だけで構成する。vec3f の直後に f32 を置いた構造体を関数へ値渡しすると、
// Android (Galaxy) で f32 のメンバーが 1 つずつずれて読まれ、陰影が壊れたため。
struct Material {
  colorRoughness : vec4f,   // rgb = 色, a = roughness
  metallicChecker : vec4f,  // x = metallic, y = checker, zw = 未使用
};

@group(0) @binding(0) var<uniform> frame : Frame;
@group(0) @binding(1) var<storage, read> vertices : array<Vertex>;
@group(0) @binding(2) var<storage, read> indices : array<u32>;
@group(0) @binding(3) var<storage, read> instances : array<Instance>;

// Visibility Buffer の 1 ピクセル (32bit):
//   上位 14bit = インスタンス番号 + 1 (0 は「何も描かれていない」)
//   下位 18bit = メッシュ内の三角形番号
const TRIANGLE_BITS = 18u;

fn packVisibility(instanceIndex : u32, triangleIndex : u32) -> u32 {
  return ((instanceIndex + 1u) << TRIANGLE_BITS) | triangleIndex;
}
