// YAML の読み取り (.mat と .scene で使う範囲だけ)
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include "file.h"
#include "math.h"
#include "types.h"

// 「キー: 値」の並び。値に使えるのは文字列、true / false、数値、[x, y, z] だけで、
// 入れ子や複数行にわたる値には対応しない。
// bool を返す関数は、失敗したら理由をファイル名と行番号つきで stderr に出す。
class YamlMap {
 public:
  YamlMap() = default;

  // ファイル全体が 1 つのマップ
  static bool LoadMap(const char* path, YamlMap& map) {
    std::vector<YamlMap> maps;
    if (!Parse(path, false, maps)) return false;
    map = std::move(maps[0]);
    return true;
  }
  // ファイル全体が「- 」で始まるマップの配列
  static bool LoadList(const char* path, std::vector<YamlMap>& maps) {
    return Parse(path, true, maps);
  }

  // keys 以外のキーがあれば失敗 (書き間違いを見つけるため)
  bool CheckKeys(std::initializer_list<const char*> keys) const {
    for (const Entry& entry : entries_)
      if (std::none_of(keys.begin(), keys.end(), [&](const char* k) { return entry.key == k; }))
        return Fail(entry.line, entry.key, "知らないキーです");
    return true;
  }

  bool Read(const char* key, std::string& value) const {
    const Entry* entry = Find(key);
    if (!entry) return false;
    value = entry->value;
    if (value.size() >= 2 && (value[0] == '"' || value[0] == '\'') && value.back() == value[0])
      value = value.substr(1, value.size() - 2);
    return !value.empty() || Fail(entry->line, key, "値がありません");
  }
  bool Read(const char* key, bool& value) const {
    const Entry* entry = Find(key);
    if (!entry) return false;
    value = entry->value == "true";
    return value || entry->value == "false" ||
           Fail(entry->line, key, "true か false ではありません");
  }
  bool Read(const char* key, f32& value) const {
    const Entry* entry = Find(key);
    if (!entry) return false;
    const char* text = entry->value.c_str();
    return (ParseNumber(text, value) && *text == '\0') ||
           Fail(entry->line, key, "数値ではありません");
  }
  bool Read(const char* key, float3& value) const {
    const Entry* entry = Find(key);
    if (!entry) return false;
    const char* text = entry->value.c_str();
    return (Consume(text, '[') && ParseNumber(text, value.x) && Consume(text, ',') &&
            ParseNumber(text, value.y) && Consume(text, ',') && ParseNumber(text, value.z) &&
            Consume(text, ']') && *text == '\0') ||
           Fail(entry->line, key, "[x, y, z] の形ではありません");
  }
  // キーがなければ value を変えずに成功とする
  template <typename T>
  bool ReadOptional(const char* key, T& value) const {
    const bool found = std::any_of(entries_.begin(), entries_.end(),
                                   [&](const Entry& entry) { return entry.key == key; });
    return !found || Read(key, value);
  }

  // 読み取った値に問題があったときに呼ぶ。常に false を返す
  bool Fail(const char* key, const char* reason) const {
    const Entry* entry = Find(key);
    return entry && Fail(entry->line, key, reason);
  }

 private:
  struct Entry {
    i32 line;
    std::string key, value;
  };

  std::string path_;
  i32 line_ = 1;  // マップの先頭行
  std::vector<Entry> entries_;

  YamlMap(const char* path, i32 line) : path_(path), line_(line) {}

  bool Fail(i32 line, const std::string& key, const char* reason) const {
    fprintf(stderr, "%s:%d: %s: %s\n", path_.c_str(), line, key.c_str(), reason);
    return false;
  }

  const Entry* Find(const char* key) const {
    for (const Entry& entry : entries_)
      if (entry.key == key) return &entry;
    Fail(line_, key, "キーがありません");
    return nullptr;
  }

  static bool Parse(const char* path, bool isList, std::vector<YamlMap>& maps) {
    std::string text;
    if (!ReadFile(path, text)) return false;
    if (!isList) maps.push_back(YamlMap(path, 1));

    size_t dashIndent = 0, keyIndent = 0;
    i32 lineNumber = 0;
    for (size_t begin = 0; begin < text.size();) {
      const size_t end = std::min(text.find('\n', begin), text.size());
      const std::string line = StripComment(text.substr(begin, end - begin));
      begin = end + 1;
      ++lineNumber;
      if (line.empty() || line == "---") continue;

      size_t indent = line.find_first_not_of(' ');
      if (isList && line.compare(indent, 2, "- ") == 0) {
        if (maps.empty()) dashIndent = indent;
        if (indent != dashIndent) return LineError(path, lineNumber, line, "字下げが不揃いです");
        maps.push_back(YamlMap(path, lineNumber));
        indent = keyIndent = line.find_first_not_of(' ', indent + 1);
      }
      if (maps.empty()) return LineError(path, lineNumber, line, "「- キー: 値」で始めてください");
      if (indent != keyIndent) return LineError(path, lineNumber, line, "字下げが不揃いです");
      if (const char* error = maps.back().AddEntry(lineNumber, line.substr(indent)))
        return LineError(path, lineNumber, line, error);
    }
    return true;
  }

  static bool LineError(const char* path, i32 number, const std::string& line,
                        const char* reason) {
    fprintf(stderr, "%s:%d: %s: %s\n", path, number, reason, line.c_str());
    return false;
  }

  // コメントと行末の空白を取り除く。YAML の # は行頭か空白の直後だけがコメントになる
  static std::string StripComment(std::string line) {
    for (size_t i = 0; i < line.size(); ++i) {
      if (line[i] == '#' && (i == 0 || line[i - 1] == ' ' || line[i - 1] == '\t')) {
        line.resize(i);
        break;
      }
    }
    line.resize(line.find_last_not_of(" \t\r") + 1);
    return line;
  }

  // 成功なら nullptr、失敗なら理由を返す
  const char* AddEntry(i32 lineNumber, const std::string& text) {
    const size_t colon = text.find(':');
    if (colon == std::string::npos || (colon + 1 < text.size() && text[colon + 1] != ' '))
      return "「キー: 値」の形ではありません";

    Entry entry{.line = lineNumber, .key = text.substr(0, colon), .value = ""};
    entry.key.resize(entry.key.find_last_not_of(" \t") + 1);
    const size_t value = text.find_first_not_of(" \t", colon + 1);
    if (value != std::string::npos) entry.value = text.substr(value);

    for (const Entry& other : entries_)
      if (other.key == entry.key) return "キーが重複しています";
    entries_.push_back(std::move(entry));
    return nullptr;
  }

  // 以下 2 つは読んだ分だけ text を進め、後ろの空白も読み飛ばす
  static bool ParseNumber(const char*& text, f32& value) {
    char* end;
    value = std::strtof(text, &end);
    if (end == text || !std::isfinite(value)) return false;
    text = end + std::strspn(end, " \t");
    return true;
  }
  static bool Consume(const char*& text, char expected) {
    if (*text != expected) return false;
    ++text;
    text += std::strspn(text, " \t");
    return true;
  }
};
