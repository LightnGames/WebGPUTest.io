// 最小限のレンダーグラフ
#pragma once
#include <webgpu/webgpu_cpp.h>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <utility>
#include <vector>

#include "core/types.h"
#include "gpu_device.h"
#include "gpu_timer.h"

// RenderGraph が持つテクスチャの番号。登録したフレームの間だけ有効
struct TextureHandle {
  static constexpr u32 kNone = ~0u;
  u32 index = kNone;
};

// パスの名前と、読み書きするテクスチャ。color と depth は片方だけでもよい
struct RenderPassInfo {
  const char* name;
  std::vector<TextureHandle> reads;
  TextureHandle color;
  TextureHandle depth;
};

// 毎フレーム、テクスチャとパスを登録して Execute() を呼ぶ。パスは登録した順に実行する。
// 各パスの読み書きの宣言から、次のことを自動で決める。
//   - テクスチャの作成と用途 (内容が同じ間は、前のフレームで作ったものを使い回す)
//   - 最初に書くパスでは 0 でクリアし、以降のパスでは前の内容に重ねる
//   - あとで使うパスがなければ、内容を保存せずに破棄する
// パスの並べ替えや、不要なパスの除去は行わない。
class RenderGraph {
 public:
  using RecordFunction = std::function<void(const wgpu::RenderPassEncoder&)>;

  // グラフの中だけで使うテクスチャを登録する
  TextureHandle CreateTexture(const char* name, wgpu::TextureFormat format, u32 width,
                              u32 height) {
    textures_.push_back({.name = name, .format = format, .width = width, .height = height});
    return {static_cast<u32>(textures_.size() - 1)};
  }

  // canvas など、グラフの外で作ったテクスチャを登録する。内容は必ず保存する
  TextureHandle ImportTexture(const char* name, wgpu::TextureView view) {
    textures_.push_back({.name = name, .imported = true, .view = std::move(view)});
    return {static_cast<u32>(textures_.size() - 1)};
  }

  // record は Execute() の中で呼ばれ、描画コマンドを記録する
  void AddPass(RenderPassInfo info, RecordFunction record) {
    passes_.push_back({std::move(info), std::move(record)});
  }

  // テクスチャの実体。record の中でだけ使える
  const wgpu::TextureView& View(TextureHandle handle) const {
    return textures_[handle.index].view;
  }

  // 全パスを encoder に記録し、登録を空に戻す。
  // 登録に誤りがあれば、何も記録せずに理由を stderr に出して false を返す
  bool Execute(const GpuDevice& gpu, const wgpu::CommandEncoder& encoder,
               const GpuTimer& timer) {
    const bool ok = Analyze();
    if (ok) {
      AllocateTextures(gpu);
      for (u32 i = 0; i < passes_.size(); ++i) RecordPass(i, encoder, timer);
    }
    textures_.clear();
    passes_.clear();
    return ok;
  }

 private:
  static constexpr u32 kNone = TextureHandle::kNone;

  struct Texture {
    const char* name;
    wgpu::TextureFormat format = wgpu::TextureFormat::Undefined;
    u32 width = 0, height = 0;
    bool imported = false;
    wgpu::TextureView view;
    // 以下は Analyze() が求める
    wgpu::TextureUsage usage = wgpu::TextureUsage::None;
    u32 firstWrite = kNone, lastUse = kNone;  // パスの番号
  };
  struct Pass {
    RenderPassInfo info;
    RecordFunction record;
  };

  std::vector<Texture> textures_;
  std::vector<Pass> passes_;
  std::vector<Texture> cache_;  // 前のフレームの textures_

  static bool Fail(const Pass& pass, const char* texture, const char* reason) {
    fprintf(stderr, "%s: %s: %s\n", pass.info.name, texture, reason);
    return false;
  }

  // 登録に誤りがないか調べ、各テクスチャの用途と使われる範囲を求める
  bool Analyze() {
    for (u32 i = 0; i < passes_.size(); ++i) {
      const Pass& pass = passes_[i];
      const auto& [name, reads, color, depth] = pass.info;
      for (const TextureHandle handle : reads) {
        if (handle.index >= textures_.size()) return Fail(pass, "reads", "無効なテクスチャです");
        Texture& texture = textures_[handle.index];
        if (handle.index == color.index || handle.index == depth.index)
          return Fail(pass, texture.name, "同じパスで読み書きしています");
        if (!texture.imported && texture.firstWrite == kNone)
          return Fail(pass, texture.name, "書き込まれる前に読んでいます");
        texture.usage |= wgpu::TextureUsage::TextureBinding;
        texture.lastUse = i;
      }
      if (color.index == kNone && depth.index == kNone)
        return Fail(pass, "color / depth", "描画先がありません");
      for (const TextureHandle handle : {color, depth}) {
        if (handle.index == kNone) continue;
        if (handle.index >= textures_.size())
          return Fail(pass, "color / depth", "無効なテクスチャです");
        Texture& texture = textures_[handle.index];
        texture.usage |= wgpu::TextureUsage::RenderAttachment;
        texture.firstWrite = std::min(texture.firstWrite, i);
        texture.lastUse = i;
      }
    }
    return true;
  }

  // 登録順が同じで内容も変わっていなければ、前のフレームのテクスチャを使う
  void AllocateTextures(const GpuDevice& gpu) {
    cache_.resize(textures_.size());
    for (size_t i = 0; i < textures_.size(); ++i) {
      Texture& texture = textures_[i];
      const Texture& cached = cache_[i];
      if (texture.imported || texture.usage == wgpu::TextureUsage::None) continue;
      if (cached.view && !cached.imported && cached.format == texture.format &&
          cached.width == texture.width && cached.height == texture.height &&
          cached.usage == texture.usage) {
        texture.view = cached.view;
        continue;
      }
      const wgpu::TextureDescriptor desc{
          .label = texture.name,
          .usage = texture.usage,
          .size = {.width = texture.width, .height = texture.height},
          .format = texture.format};
      texture.view = gpu.Get().CreateTexture(&desc).CreateView();
    }
    cache_ = textures_;
  }

  void RecordPass(u32 index, const wgpu::CommandEncoder& encoder, const GpuTimer& timer) {
    const auto& [info, record] = passes_[index];
    wgpu::RenderPassDescriptor desc{
        .label = info.name,
        .timestampWrites = timer.PassWrites(index == 0, index == passes_.size() - 1)};

    wgpu::RenderPassColorAttachment color;
    if (info.color.index != kNone) {
      const Texture& texture = textures_[info.color.index];
      color = {.view = texture.view,
               .loadOp = LoadOp(texture, index),
               .storeOp = StoreOp(texture, index),
               .clearValue = {0, 0, 0, 0}};
      desc.colorAttachmentCount = 1;
      desc.colorAttachments = &color;
    }
    wgpu::RenderPassDepthStencilAttachment depth;
    if (info.depth.index != kNone) {
      const Texture& texture = textures_[info.depth.index];
      depth = {.view = texture.view,
               .depthLoadOp = LoadOp(texture, index),
               .depthStoreOp = StoreOp(texture, index),
               .depthClearValue = 0.0f};  // reverse-Z なので 0 が最も遠い
      desc.depthStencilAttachment = &depth;
    }

    wgpu::RenderPassEncoder pass = encoder.BeginRenderPass(&desc);
    record(pass);
    pass.End();
  }

  static wgpu::LoadOp LoadOp(const Texture& texture, u32 pass) {
    return texture.firstWrite == pass ? wgpu::LoadOp::Clear : wgpu::LoadOp::Load;
  }
  static wgpu::StoreOp StoreOp(const Texture& texture, u32 pass) {
    return texture.imported || texture.lastUse > pass ? wgpu::StoreOp::Store
                                                      : wgpu::StoreOp::Discard;
  }
};
