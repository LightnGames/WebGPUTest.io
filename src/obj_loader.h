// Wavefront OBJ ファイルの読み込み
#pragma once
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "math.h"
#include "mesh.h"
#include "types.h"

// 対応: v, vt, vn, f (多角形は扇状に三角形へ分割、負の番号も可)
// 無視: マテリアルやグループなど、それ以外の行
// 法線のない面には面法線を、UV のない頂点には (0, 0) を使う。
class ObjLoader {
 public:
  // 失敗したら理由を stderr に出して false を返す
  static bool Load(const char* path, Mesh& mesh) {
    std::string text;
    if (!ReadFile(path, text)) {
      fprintf(stderr, "%s: ファイルを読み込めません\n", path);
      return false;
    }

    ObjLoader loader;
    i32 lineNumber = 0;
    for (size_t begin = 0; begin < text.size();) {
      const size_t end = std::min(text.find('\n', begin), text.size());
      const std::string line = text.substr(begin, end - begin);
      begin = end + 1;
      ++lineNumber;
      if (!loader.ParseLine(line.c_str())) {
        fprintf(stderr, "%s:%d: 解釈できない行です: %s\n", path, lineNumber, line.c_str());
        return false;
      }
    }
    if (loader.mesh_.indices.empty()) {
      fprintf(stderr, "%s: 面がありません\n", path);
      return false;
    }
    mesh = std::move(loader.mesh_);
    return true;
  }

 private:
  static constexpr i32 kNone = -1;
  using Corner = std::array<i32, 3>;  // v, vt, vn の番号 (0 始まり、なければ kNone)

  std::vector<float3> positions_;
  std::vector<std::array<f32, 2>> uvs_;
  std::vector<float3> normals_;
  std::map<Corner, u32> vertexIndices_;  // 同じ組み合わせの頂点を共有する
  Mesh mesh_;

  static bool ReadFile(const char* path, std::string& text) {
    std::FILE* file = std::fopen(path, "rb");
    if (!file) return false;
    char buffer[4096];
    while (const size_t size = std::fread(buffer, 1, sizeof(buffer), file))
      text.append(buffer, size);
    const bool ok = !std::ferror(file);
    std::fclose(file);
    return ok;
  }

  bool ParseLine(const char* line) {
    line += std::strspn(line, " \t");
    const size_t length = std::strcspn(line, " \t\r");
    const std::string keyword(line, length);
    const char* values = line + length;

    if (keyword == "v") {
      float3 p;
      if (!ParseFloats(values, {&p.x, &p.y, &p.z})) return false;
      positions_.push_back(p);
    } else if (keyword == "vt") {
      std::array<f32, 2> uv;
      if (!ParseFloats(values, {&uv[0], &uv[1]})) return false;
      uvs_.push_back(uv);
    } else if (keyword == "vn") {
      float3 n;
      if (!ParseFloats(values, {&n.x, &n.y, &n.z})) return false;
      normals_.push_back(n);
    } else if (keyword == "f") {
      return ParseFace(values);
    }
    return true;
  }

  static bool ParseFloats(const char* text, std::initializer_list<f32*> values) {
    for (f32* value : values) {
      char* end;
      *value = std::strtof(text, &end);
      if (end == text) return false;
      text = end;
    }
    return true;
  }

  // "v", "v/vt", "v//vn", "v/vt/vn" のいずれかが 3 つ以上並ぶ
  bool ParseFace(const char* text) {
    std::vector<Corner> corners;
    for (text += std::strspn(text, " \t\r"); *text; text += std::strspn(text, " \t\r")) {
      Corner corner{kNone, kNone, kNone};
      if (!ParseIndex(text, positions_.size(), corner[0])) return false;
      if (*text == '/') {
        ++text;
        if (*text != '/' && !ParseIndex(text, uvs_.size(), corner[1])) return false;
        if (*text == '/' && !ParseIndex(++text, normals_.size(), corner[2])) return false;
      }
      if (*text && !std::strchr(" \t\r", *text)) return false;
      corners.push_back(corner);
    }
    if (corners.size() < 3) return false;

    for (size_t i = 2; i < corners.size(); ++i)
      AddTriangle(corners[0], corners[i - 1], corners[i]);
    return true;
  }

  // 1 始まりの番号か、末尾から数える負の番号を読み、0 始まりに直す
  static bool ParseIndex(const char*& text, size_t count, i32& index) {
    char* end;
    const long value = std::strtol(text, &end, 10);
    if (end == text) return false;
    text = end;
    index = static_cast<i32>(value > 0 ? value - 1 : static_cast<long>(count) + value);
    return value != 0 && index >= 0 && static_cast<size_t>(index) < count;
  }

  void AddTriangle(const Corner& a, const Corner& b, const Corner& c) {
    const float3 p = positions_[a[0]];
    const float3 cross = Cross(positions_[b[0]] - p, positions_[c[0]] - p);
    if (Dot(cross, cross) == 0) return;  // 潰れた三角形は描かれない
    const float3 faceNormal = Normalize(cross);
    for (const Corner* corner : {&a, &b, &c})
      mesh_.indices.push_back(AddVertex(*corner, faceNormal));
  }

  u32 AddVertex(const Corner& corner, float3 faceNormal) {
    const u32 next = static_cast<u32>(mesh_.vertices.size());
    const bool hasNormal = corner[2] != kNone;
    if (hasNormal) {  // 面法線を使う頂点は、面ごとに法線が違うので共有しない
      const auto [found, inserted] = vertexIndices_.try_emplace(corner, next);
      if (!inserted) return found->second;
    }
    const std::array<f32, 2> uv =
        corner[1] != kNone ? uvs_[corner[1]] : std::array<f32, 2>{0, 0};
    mesh_.vertices.push_back({.position = positions_[corner[0]],
                              .u = uv[0],
                              .normal = hasNormal ? normals_[corner[2]] : faceNormal,
                              .v = uv[1]});
    return next;
  }
};
