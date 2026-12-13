// タイムスタンプクエリによる GPU 時間の計測
#pragma once
#include <webgpu/webgpu_cpp.h>

#include "core/types.h"
#include "frame_timer.h"
#include "gpu_device.h"

// 最初のパスの開始から最後のパスの終了までにかかった時間を測る。
// 結果は数フレーム遅れて届くので、読み戻し用のバッファを使い回す。
// device に timestamp-query 機能がなければ何もしない。
class GpuTimer {
 public:
  void Initialize(const GpuDevice& gpu) {
    supported_ = gpu.Get().HasFeature(wgpu::FeatureName::TimestampQuery);
    if (!supported_) return;

    wgpu::QuerySetDescriptor desc{.type = wgpu::QueryType::Timestamp, .count = kCount};
    wgpu::QuerySet querySet = gpu.Get().CreateQuerySet(&desc);
    // 必要なのは 0 番と 3 番だけだが、片方の書き込みを省くと emdawnwebgpu が
    // 未定義値 (0xffffffff) をそのまま渡してエラーになるため、両方とも指定する
    begin_ = {
        .querySet = querySet, .beginningOfPassWriteIndex = 0, .endOfPassWriteIndex = 1};
    end_ = {.querySet = querySet, .beginningOfPassWriteIndex = 2, .endOfPassWriteIndex = 3};
    single_ = {
        .querySet = querySet, .beginningOfPassWriteIndex = 0, .endOfPassWriteIndex = 3};
    resolved_ = gpu.CreateBuffer(
        wgpu::BufferUsage::QueryResolve | wgpu::BufferUsage::CopySrc, nullptr, kSize);
    for (Readback& readback : readbacks_)
      readback.buffer = gpu.CreateBuffer(wgpu::BufferUsage::MapRead, nullptr, kSize);
  }

  bool Supported() const { return supported_; }

  // 各パスの timestampWrites に渡す値
  const wgpu::PassTimestampWrites* PassWrites(bool isFirst, bool isLast) const {
    if (!supported_ || (!isFirst && !isLast)) return nullptr;
    return isFirst && isLast ? &single_ : isFirst ? &begin_ : &end_;
  }

  // 全パスを記録したあと、Finish() の前に呼ぶ
  void Resolve(const wgpu::CommandEncoder& encoder) {
    pending_ = nullptr;
    if (!supported_) return;
    for (Readback& readback : readbacks_)
      if (!readback.busy) pending_ = &readback;
    if (!pending_) return;  // 全バッファが読み戻し待ちなら、このフレームは測らない

    encoder.ResolveQuerySet(begin_.querySet, 0, kCount, resolved_, 0);
    encoder.CopyBufferToBuffer(resolved_, 0, pending_->buffer, 0, kSize);
  }

  // Submit() のあとに呼ぶ
  void Read() {
    if (!pending_) return;
    Readback* readback = pending_;
    readback->busy = true;
    readback->buffer.MapAsync(
        wgpu::MapMode::Read, 0, kSize, wgpu::CallbackMode::AllowSpontaneous,
        [this, readback](wgpu::MapAsyncStatus status, wgpu::StringView) {
          readback->busy = false;
          if (status != wgpu::MapAsyncStatus::Success) return;
          const u64* time =
              static_cast<const u64*>(readback->buffer.GetConstMappedRange(0, kSize));
          // GPU の時計はまれに巻き戻るので、その回は捨てる
          if (time[3] >= time[0]) average_.Add(static_cast<double>(time[3] - time[0]) * 1e-6);
          readback->buffer.Unmap();
        });
  }

  // 前回の呼び出し以降の平均 (ミリ秒)。まだ結果がなければ NaN
  f32 TakeAverageMs() { return average_.Take(); }

 private:
  static constexpr u32 kCount = 4;
  static constexpr size_t kSize = kCount * sizeof(u64);

  struct Readback {
    wgpu::Buffer buffer;
    bool busy = false;
  };

  bool supported_ = false;
  wgpu::PassTimestampWrites begin_, end_, single_;
  wgpu::Buffer resolved_;
  Readback readbacks_[4];
  Readback* pending_ = nullptr;
  Average average_;
};
