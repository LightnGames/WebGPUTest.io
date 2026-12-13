// パス 1: どの三角形が見えているかだけを書き込む

struct VertexOut {
  @builtin(position) position : vec4f,
  @location(0) @interpolate(flat) id : u32,
};

// インデックスをシェーダーで引く (vertex pulling) ので、vertex_index / 3 が
// そのまま三角形番号になる。primitive_index 拡張は不要。
@vertex fn vs(@builtin(vertex_index) vertexIndex : u32,
              @builtin(instance_index) instanceIndex : u32) -> VertexOut {
  let instance = instances[instanceIndex];
  let vertex = vertices[indices[instance.firstIndex + vertexIndex]];

  var out : VertexOut;
  out.position = frame.viewProj * (instance.model * vec4f(vertex.position, 1));
  out.id = packVisibility(instanceIndex, vertexIndex / 3u);
  return out;
}

@fragment fn fs(in : VertexOut) -> @location(0) u32 {
  return in.id;
}
