// フレームレートと処理時間の集計
#pragma once
#include <limits>

#include "core/types.h"

// 前回の Take() 以降に追加された値の平均
class Average {
 public:
  void Add(double value) {
    total_ += value;
    ++count_;
  }
  // 平均を返して集計をやり直す。値が 1 つもなければ NaN
  f32 Take() {
    const double average =
        count_ ? total_ / count_ : std::numeric_limits<double>::quiet_NaN();
    total_ = 0;
    count_ = 0;
    return static_cast<f32>(average);
  }

 private:
  double total_ = 0;
  u32 count_ = 0;
};

class FrameTimer {
 public:
  // 毎フレーム 1 回、現在時刻 (ミリ秒) を渡して呼ぶ。
  // 計測区間が終わったフレームだけ true を返し、Fps() が更新される。
  bool Tick(double now) {
    const double interval = now - previous_;
    previous_ = now;
    // 最初のフレームと、タブが隠れて描画が止まっていた期間は計測に含めない
    if (interval > kPausedMs) {
      Restart();
      return false;
    }

    ++frames_;
    total_ += interval;
    if (total_ < kWindowMs) return false;

    fps_ = static_cast<f32>(frames_ * 1000.0 / total_);
    Restart();
    return true;
  }
  f32 Fps() const { return fps_; }

 private:
  static constexpr double kWindowMs = 500;
  static constexpr double kPausedMs = 1000;

  double previous_ = -2 * kPausedMs;
  double total_ = 0;
  u32 frames_ = 0;
  f32 fps_ = 0;

  void Restart() {
    total_ = 0;
    frames_ = 0;
  }
};
