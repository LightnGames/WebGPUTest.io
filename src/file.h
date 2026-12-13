// ファイルの読み込み
#pragma once
#include <cstdio>
#include <string>

// ファイル全体を text に読み込む。失敗したら理由を stderr に出して false を返す
inline bool ReadFile(const char* path, std::string& text) {
  std::FILE* file = std::fopen(path, "rb");
  bool ok = file != nullptr;
  if (file) {
    char buffer[4096];
    while (const size_t size = std::fread(buffer, 1, sizeof(buffer), file))
      text.append(buffer, size);
    ok = !std::ferror(file);
    std::fclose(file);
  }
  if (!ok) fprintf(stderr, "%s: ファイルを読み込めません\n", path);
  return ok;
}
