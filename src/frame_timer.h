// 描画ループのフレームレート計測
#pragma once
#include <algorithm>

#include "types.h"

struct FrameStats {
  f32 fps;
  f32 averageMs;  // フレーム間隔の平均
  f32 maxMs;      // フレーム間隔の最大 (引っかかりの目安)
};

class FrameTimer {
 public:
  // 毎フレーム 1 回、現在時刻 (ミリ秒) を渡して呼ぶ。
  // 計測区間が終わったフレームだけ true を返し、stats に結果を書く。
  bool Tick(double now, FrameStats& stats) {
    const double interval = now - previous_;
    previous_ = now;
    // 最初のフレームと、タブが隠れて描画が止まっていた期間は計測に含めない
    if (interval > kPausedMs) {
      Restart();
      return false;
    }

    ++frames_;
    total_ += interval;
    max_ = std::max(max_, interval);
    if (total_ < kWindowMs) return false;

    stats = {.fps = static_cast<f32>(frames_ * 1000.0 / total_),
             .averageMs = static_cast<f32>(total_ / frames_),
             .maxMs = static_cast<f32>(max_)};
    Restart();
    return true;
  }

 private:
  static constexpr double kWindowMs = 500;
  static constexpr double kPausedMs = 1000;

  double previous_ = -2 * kPausedMs;
  double total_ = 0;
  double max_ = 0;
  u32 frames_ = 0;

  void Restart() {
    total_ = 0;
    max_ = 0;
    frames_ = 0;
  }
};
