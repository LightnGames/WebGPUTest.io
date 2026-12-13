// パス 2: Visibility Buffer から頂点属性を復元してシェーディングする

@group(0) @binding(4) var<storage, read> materials : array<Material>;
@group(0) @binding(5) var visibility : texture_2d<u32>;

// index.html の views と同じ順番
const VIEW_FINAL = 0u;
const VIEW_TRIANGLE = 1u;
const VIEW_INSTANCE = 2u;
const VIEW_MATERIAL = 3u;
const VIEW_BARYCENTRIC = 4u;
const VIEW_WIREFRAME = 5u;
const VIEW_NORMAL = 6u;
const VIEW_UV = 7u;
const VIEW_DEPTH = 8u;
const VIEW_MIP = 9u;
const VIEW_TRIANGLE_SIZE = 10u;

const SKY = vec3f(0.35, 0.50, 0.75);
const GROUND = vec3f(0.20, 0.18, 0.16);
const SUN_DIRECTION = vec3f(0.48, 0.77, 0.42);
const PI = 3.14159265;

@vertex fn vs(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f {
  // 画面全体を覆う 1 枚の三角形
  return vec4f(f32(i & 1u) * 4 - 1, f32(i >> 1u) * 4 - 1, 0, 1);
}

// ---- 属性の復元 ----

fn cross2(a : vec2f, b : vec2f) -> f32 {
  return a.x * b.y - a.y * b.x;
}

fn pixelToNdc(pixel : vec2f) -> vec2f {
  return (pixel / frame.resolution * 2 - 1) * vec2f(1, -1);
}

// パースペクティブ補正済みの重心座標。w で割らずに同次座標のまま計算するので、
// 頂点がカメラの後ろにある三角形 (足元の床など) でも正しい。
fn barycentricAt(clip : array<vec4f, 3>, pixel : vec2f) -> vec3f {
  let ndc = pixelToNdc(pixel);
  let a = clip[0].xy - ndc * clip[0].w;
  let b = clip[1].xy - ndc * clip[1].w;
  let c = clip[2].xy - ndc * clip[2].w;
  let e = vec3f(cross2(b, c), cross2(c, a), cross2(a, b));
  return e / (e.x + e.y + e.z);
}

// ---- シェーディング ----

fn skyColor(direction : vec3f) -> vec3f {
  return mix(GROUND, SKY, smoothstep(-0.2, 0.3, direction.y));
}

// 市松模様をピクセルの占める範囲で積分し、遠方のモアレを防ぐ
fn filteredChecker(uv : vec2f, dx : vec2f, dy : vec2f) -> f32 {
  let width = max(abs(dx), abs(dy)) + 1e-4;
  let a = abs(fract((uv - 0.5 * width) * 0.5) - 0.5);
  let b = abs(fract((uv + 0.5 * width) * 0.5) - 0.5);
  let i = 2 * (a - b) / width;
  return 0.5 - 0.5 * i.x * i.y;
}

fn shade(baseColor : vec3f, roughness : f32, metallic : f32, n : vec3f, v : vec3f) -> vec3f {
  let l = normalize(SUN_DIRECTION);
  let h = normalize(l + v);
  let nl = max(dot(n, l), 0);
  let nv = max(dot(n, v), 1e-3);
  let nh = max(dot(n, h), 0);

  let f0 = mix(vec3f(0.04), baseColor, metallic);
  let diffuseColor = baseColor * (1 - metallic);

  // 太陽光 (GGX)
  // roughness が 0 だと影側で 0 * 無限大 (NaN) になるので、下限を設ける
  let a = max(roughness * roughness, 0.002);
  let d = nh * nh * (a * a - 1) + 1;
  let distribution = a * a / (PI * d * d);
  let k = a * 0.5;
  let visible = 0.25 / ((nl * (1 - k) + k) * (nv * (1 - k) + k));
  let fresnel = f0 + (1 - f0) * pow(1 - max(dot(h, v), 0), 5);
  let sun = (diffuseColor / PI + distribution * visible * fresnel) * nl * 4;

  // 空と地面からの環境光
  let ambient = diffuseColor * skyColor(n) + f0 * skyColor(reflect(-v, n));
  return sun + ambient;
}

fn toDisplay(color : vec3f) -> vec4f {
  // ACES の近似式でトーンマップし、sRGB 相当のガンマをかける
  let x = color * 0.6;
  let mapped = saturate(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14));
  return vec4f(pow(mapped, vec3f(1 / 2.2)), 1);
}

// ---- デバッグ表示用の色 ----

fn idColor(id : u32) -> vec3f {
  var h = id * 747796405u + 2891336453u;
  h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
  h = (h >> 22u) ^ h;
  return 0.2 + 0.8 * vec3f(f32(h & 255u), f32((h >> 8u) & 255u), f32((h >> 16u) & 255u)) / 255;
}

// 少数の番号を見分けやすいよう、黄金比ずつ色相をずらす
fn hueColor(id : u32) -> vec3f {
  return 0.5 + 0.5 * cos(2 * PI * (f32(id) * 0.618034 + vec3f(0, 0.33, 0.67)));
}

// 0 = 青, 0.5 = 緑, 1 = 赤
fn heat(value : f32) -> vec3f {
  let t = saturate(value);
  return saturate(vec3f(t * 2 - 1, 1 - abs(t * 2 - 1), 1 - t * 2));
}

@fragment fn fs(@builtin(position) position : vec4f) -> @location(0) vec4f {
  let id = textureLoad(visibility, vec2u(position.xy), 0).r;
  if (id == 0) {
    if (frame.debugView == VIEW_FINAL || frame.debugView == VIEW_WIREFRAME) {
      return toDisplay(SKY);
    }
    return vec4f(0.05, 0.05, 0.05, 1);
  }

  // 1. ID から三角形の 3 頂点を引き、頂点シェーダーと同じ変換をする
  let instanceIndex = (id >> TRIANGLE_BITS) - 1;
  let triangleIndex = id & ((1u << TRIANGLE_BITS) - 1);
  let instance = instances[instanceIndex];
  let material = materials[instance.material];

  var corners : array<Vertex, 3>;
  var world : array<vec3f, 3>;
  var clip : array<vec4f, 3>;
  for (var i = 0u; i < 3; i++) {
    corners[i] = vertices[indices[instance.firstIndex + triangleIndex * 3 + i]];
    world[i] = (instance.model * vec4f(corners[i].position, 1)).xyz;
    clip[i] = frame.viewProj * vec4f(world[i], 1);
  }

  // 2. 重心座標と、右隣・下隣のピクセルとの差分 (ddx / ddy に相当) を求める
  let bary = barycentricAt(clip, position.xy);
  let baryDx = barycentricAt(clip, position.xy + vec2f(1, 0)) - bary;
  let baryDy = barycentricAt(clip, position.xy + vec2f(0, 1)) - bary;

  // 3. 属性を補間する
  let uvs = mat3x2f(corners[0].u, corners[0].v, corners[1].u, corners[1].v,
                    corners[2].u, corners[2].v);
  let uv = uvs * bary;
  let uvDx = uvs * baryDx;
  let uvDy = uvs * baryDy;
  let worldPosition = mat3x3f(world[0], world[1], world[2]) * bary;
  let localNormal = mat3x3f(corners[0].normal, corners[1].normal, corners[2].normal) * bary;
  let normal = normalize((instance.model * vec4f(localNormal, 0)).xyz);
  let viewDepth = dot(vec3f(clip[0].w, clip[1].w, clip[2].w), bary);

  switch (frame.debugView) {
    case VIEW_TRIANGLE: { return vec4f(idColor(id), 1); }
    case VIEW_INSTANCE: { return vec4f(idColor(instanceIndex), 1); }
    case VIEW_MATERIAL: { return vec4f(hueColor(instance.material), 1); }
    case VIEW_BARYCENTRIC: { return vec4f(bary, 1); }
    case VIEW_NORMAL: { return vec4f(normal * 0.5 + 0.5, 1); }
    case VIEW_UV: { return vec4f(fract(uv), 0, 1); }
    case VIEW_DEPTH: { return vec4f(vec3f(exp(-viewDepth * 0.04)), 1); }
    case VIEW_MIP: {
      // UV 1 あたり 1024 テクセルのテクスチャを貼った場合のミップレベル
      let texels = max(length(uvDx), length(uvDy)) * 1024;
      return vec4f(heat(log2(max(texels, 1)) / 10), 1);
    }
    case VIEW_TRIANGLE_SIZE: {
      // 近クリップ面をまたぐ三角形は十分大きいものとして扱う
      var area = 1024.0;
      if (min(clip[0].w, min(clip[1].w, clip[2].w)) > 0) {
        let a = clip[0].xy / clip[0].w;
        let b = clip[1].xy / clip[1].w;
        let c = clip[2].xy / clip[2].w;
        area = abs(cross2(b - a, c - a)) * 0.125 * frame.resolution.x * frame.resolution.y;
      }
      return vec4f(heat(1 - log2(max(area, 1)) / 10), 1);
    }
    default: {}
  }

  // 4. シェーディング
  let roughness = material.colorRoughness.a;
  let metallic = material.metallicChecker.x;
  let s = material.metallicChecker.y;
  var baseColor = material.colorRoughness.rgb;
  if (s > 0) {
    baseColor *= mix(0.35, 1.0, filteredChecker(uv * s, uvDx * s, uvDy * s));
  }
  let toCamera = frame.cameraPosition - worldPosition;
  var color = shade(baseColor, roughness, metallic, normal, normalize(toCamera));
  let fog = length(toCamera) * 0.016;
  color = mix(SKY, color, exp(-fog * fog));

  if (frame.debugView == VIEW_WIREFRAME) {
    // 重心座標をその勾配で割ると、各辺までの距離がピクセル単位で得られる
    let gradient = sqrt(baryDx * baryDx + baryDy * baryDy);
    let edge = bary / max(gradient, vec3f(1e-9));
    let distance = min(edge.x, min(edge.y, edge.z));
    color = mix(vec3f(0.01), color, 0.25 + 0.75 * smoothstep(0.5, 1.5, distance));
  }
  return toDisplay(color);
}
