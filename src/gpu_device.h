// wgpu::Device の薄いラッパー。バッファとシェーダーの作成をまとめる。
#pragma once
#include <webgpu/webgpu_cpp.h>

#include <cstddef>
#include <string_view>
#include <utility>
#include <vector>

class GpuDevice {
 public:
  GpuDevice() = default;
  explicit GpuDevice(wgpu::Device device) : device_(std::move(device)) {}

  // ラッパーにない機能は wgpu::Device を直接使う
  const wgpu::Device& Get() const { return device_; }

  // あとから書き込めるバッファを作る。data が nullptr でなければ初期値として転送する
  wgpu::Buffer CreateBuffer(wgpu::BufferUsage usage, const void* data, size_t size) const {
    wgpu::BufferDescriptor desc{.usage = usage | wgpu::BufferUsage::CopyDst, .size = size};
    wgpu::Buffer buffer = device_.CreateBuffer(&desc);
    if (data) device_.GetQueue().WriteBuffer(buffer, 0, data, size);
    return buffer;
  }

  // data の内容を初期値とするストレージバッファを作る
  template <typename T>
  wgpu::Buffer CreateStorageBuffer(const std::vector<T>& data) const {
    return CreateBuffer(wgpu::BufferUsage::Storage, data.data(), data.size() * sizeof(T));
  }

  wgpu::ShaderModule CreateShader(std::string_view code) const {
    wgpu::ShaderSourceWGSL wgsl;
    wgsl.code = code;
    wgpu::ShaderModuleDescriptor desc{.nextInChain = &wgsl};
    return device_.CreateShaderModule(&desc);
  }

 private:
  wgpu::Device device_;
};
