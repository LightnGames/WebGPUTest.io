// WebAssembly (C++) + WebGPU による Visibility Buffer レンダリング
//
//   パス 1 (visibility.wgsl): 全メッシュを描き、三角形の ID だけを R32Uint に書く
//   パス 2 (resolve.wgsl):    ID から頂点属性を復元し、見えているピクセルだけを陰影付けする
#include <emscripten/emscripten.h>
#include <emscripten/html5.h>
#include <webgpu/webgpu_cpp.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>

#include "core/math.h"
#include "core/types.h"
#include "frame_timer.h"
#include "gpu_device.h"
#include "gpu_timer.h"
#include "scene.h"

static const unsigned char kCommonWgsl[] = {
#embed "shaders/common.wgsl"
    , 0};
static const unsigned char kVisibilityWgsl[] = {
#embed "shaders/visibility.wgsl"
    , 0};
static const unsigned char kResolveWgsl[] = {
#embed "shaders/resolve.wgsl"
    , 0};

static constexpr wgpu::TextureFormat kVisibilityFormat = wgpu::TextureFormat::R32Uint;
static constexpr wgpu::TextureFormat kDepthFormat = wgpu::TextureFormat::Depth32Float;

// shaders/common.wgsl の Frame
struct FrameUniforms {
  float4x4 viewProj;
  float3 cameraPosition;
  u32 debugView;
  f32 resolution[2];
  f32 padding[2];
};
static_assert(sizeof(FrameUniforms) == 96);

static wgpu::Instance instance;
static wgpu::Adapter adapter;
static GpuDevice gpu;
static wgpu::Surface surface;
static wgpu::TextureFormat surfaceFormat;

static Scene scene;
static wgpu::Buffer frameBuffer, vertexBuffer, indexBuffer, instanceBuffer, materialBuffer;
static wgpu::RenderPipeline visibilityPipeline, resolvePipeline;
static wgpu::BindGroup visibilityBindGroup;

// 画面サイズに依存するもの
static u32 width, height;
static wgpu::TextureView visibilityView, depthView;
static wgpu::BindGroup resolveBindGroup;

// 計測
static FrameTimer frameTimer;
static Average cpuTime;
static GpuTimer gpuTimer;

// ---- ページ (index.html) から操作する状態 ----

static u32 debugView = 0;
static bool animating = true;
static f32 cameraYaw = 0.6f, cameraPitch = 0.42f, cameraDistance = 17.0f;

extern "C" {
EMSCRIPTEN_KEEPALIVE void SetDebugView(i32 view) { debugView = view; }
EMSCRIPTEN_KEEPALIVE void SetAnimating(bool enabled) { animating = enabled; }
EMSCRIPTEN_KEEPALIVE void Orbit(f32 yaw, f32 pitch) {
  cameraYaw += yaw;
  cameraPitch = std::clamp(cameraPitch + pitch, 0.02f, 1.5f);
}
EMSCRIPTEN_KEEPALIVE void Zoom(f32 scale) {
  cameraDistance = std::clamp(cameraDistance * scale, 2.0f, 60.0f);
}
}

// 計測結果をページに渡す。gpuMs は計測できない端末では負、結果待ちなら NaN
EM_JS(void, ShowStats, (f32 fps, f32 cpuMs, f32 gpuMs, u32 vertices, u32 triangles, u32 instances), {
  Module.onStats({ fps, cpuMs, gpuMs, vertices, triangles, instances });
});

// ---- 初期化 ----

// 全シェーダーで共有する定義 (common.wgsl) を先頭に付ける
static std::string WithCommon(const unsigned char* source) {
  return std::string(reinterpret_cast<const char*>(kCommonWgsl)) +
         reinterpret_cast<const char*>(source);
}

static void CreatePipelines() {
  {
    wgpu::ShaderModule shader = gpu.CreateShader(WithCommon(kVisibilityWgsl));
    wgpu::ColorTargetState target{.format = kVisibilityFormat};
    wgpu::FragmentState fragment{.module = shader, .targetCount = 1, .targets = &target};
    wgpu::DepthStencilState depth{.format = kDepthFormat,
                                  .depthWriteEnabled = true,
                                  .depthCompare = wgpu::CompareFunction::Greater};
    wgpu::RenderPipelineDescriptor desc{.label = "visibility",
                                        .vertex = {.module = shader},
                                        .primitive = {.cullMode = wgpu::CullMode::Back},
                                        .depthStencil = &depth,
                                        .fragment = &fragment};
    visibilityPipeline = gpu.Get().CreateRenderPipeline(&desc);
  }
  {
    wgpu::ShaderModule shader = gpu.CreateShader(WithCommon(kResolveWgsl));
    wgpu::ColorTargetState target{.format = surfaceFormat};
    wgpu::FragmentState fragment{.module = shader, .targetCount = 1, .targets = &target};
    wgpu::RenderPipelineDescriptor desc{
        .label = "resolve", .vertex = {.module = shader}, .fragment = &fragment};
    resolvePipeline = gpu.Get().CreateRenderPipeline(&desc);
  }
}

static void Initialize() {
  wgpu::EmscriptenSurfaceSourceCanvasHTMLSelector canvas;
  canvas.selector = "#canvas";
  wgpu::SurfaceDescriptor surfaceDesc{.nextInChain = &canvas};
  surface = instance.CreateSurface(&surfaceDesc);
  wgpu::SurfaceCapabilities capabilities;
  surface.GetCapabilities(adapter, &capabilities);
  surfaceFormat = capabilities.formats[0];

  frameBuffer = gpu.CreateBuffer(wgpu::BufferUsage::Uniform, nullptr, sizeof(FrameUniforms));
  vertexBuffer = gpu.CreateStorageBuffer(scene.vertices);
  indexBuffer = gpu.CreateStorageBuffer(scene.indices);
  instanceBuffer = gpu.CreateStorageBuffer(scene.instances);
  materialBuffer = gpu.CreateStorageBuffer(scene.materials);

  CreatePipelines();
  gpuTimer.Initialize(gpu);

  const wgpu::BindGroupEntry entries[] = {
      {.binding = 0, .buffer = frameBuffer},
      {.binding = 1, .buffer = vertexBuffer},
      {.binding = 2, .buffer = indexBuffer},
      {.binding = 3, .buffer = instanceBuffer},
  };
  wgpu::BindGroupDescriptor desc{.layout = visibilityPipeline.GetBindGroupLayout(0),
                                 .entryCount = std::size(entries),
                                 .entries = entries};
  visibilityBindGroup = gpu.Get().CreateBindGroup(&desc);
}

// ---- 毎フレームの処理 ----

static wgpu::TextureView CreateTarget(wgpu::TextureFormat format, wgpu::TextureUsage usage) {
  wgpu::TextureDescriptor desc{
      .usage = usage, .size = {.width = width, .height = height}, .format = format};
  return gpu.Get().CreateTexture(&desc).CreateView();
}

// canvas の表示サイズが変わっていたら、描画先を作り直す
static void ResizeIfNeeded() {
  double cssWidth, cssHeight;
  emscripten_get_element_css_size("#canvas", &cssWidth, &cssHeight);
  const double ratio = emscripten_get_device_pixel_ratio();
  const u32 w = std::clamp(static_cast<i32>(cssWidth * ratio), 1, 8192);
  const u32 h = std::clamp(static_cast<i32>(cssHeight * ratio), 1, 8192);
  if (w == width && h == height) return;
  width = w;
  height = h;

  emscripten_set_canvas_element_size("#canvas", width, height);
  wgpu::SurfaceConfiguration config{
      .device = gpu.Get(), .format = surfaceFormat, .width = width, .height = height};
  surface.Configure(&config);

  visibilityView = CreateTarget(kVisibilityFormat, wgpu::TextureUsage::RenderAttachment |
                                                       wgpu::TextureUsage::TextureBinding);
  depthView = CreateTarget(kDepthFormat, wgpu::TextureUsage::RenderAttachment);

  const wgpu::BindGroupEntry entries[] = {
      {.binding = 0, .buffer = frameBuffer},
      {.binding = 1, .buffer = vertexBuffer},
      {.binding = 2, .buffer = indexBuffer},
      {.binding = 3, .buffer = instanceBuffer},
      {.binding = 4, .buffer = materialBuffer},
      {.binding = 5, .textureView = visibilityView},
  };
  wgpu::BindGroupDescriptor desc{.layout = resolvePipeline.GetBindGroupLayout(0),
                                 .entryCount = std::size(entries),
                                 .entries = entries};
  resolveBindGroup = gpu.Get().CreateBindGroup(&desc);
}

static void UpdateBuffers() {
  static double previous = emscripten_get_now();
  static f32 time = 0;
  const double now = emscripten_get_now();
  if (animating) {
    time += static_cast<f32>(std::min(now - previous, 100.0) * 0.001);
    scene.Animate(time);
    gpu.Get().GetQueue().WriteBuffer(instanceBuffer, 0, scene.instances.data(),
                                     scene.instances.size() * sizeof(Instance));
  }
  previous = now;

  const float3 target{0, 0.8f, 0};
  const float3 offset{std::cos(cameraPitch) * std::sin(cameraYaw), std::sin(cameraPitch),
                      std::cos(cameraPitch) * std::cos(cameraYaw)};
  const float3 eye = target + offset * cameraDistance;
  const f32 aspect = static_cast<f32>(width) / static_cast<f32>(height);
  const FrameUniforms uniforms{
      .viewProj = Perspective(0.9f, aspect, 0.1f) * LookAt(eye, target),
      .cameraPosition = eye,
      .debugView = debugView,
      .resolution = {static_cast<f32>(width), static_cast<f32>(height)}};
  gpu.Get().GetQueue().WriteBuffer(frameBuffer, 0, &uniforms, sizeof(uniforms));
}

static void Render() {
  wgpu::SurfaceTexture surfaceTexture;
  surface.GetCurrentTexture(&surfaceTexture);
  if (!surfaceTexture.texture) return;

  wgpu::CommandEncoder encoder = gpu.Get().CreateCommandEncoder();
  {
    wgpu::RenderPassColorAttachment color{.view = visibilityView,
                                          .loadOp = wgpu::LoadOp::Clear,
                                          .storeOp = wgpu::StoreOp::Store,
                                          .clearValue = {0, 0, 0, 0}};
    wgpu::RenderPassDepthStencilAttachment depth{.view = depthView,
                                                 .depthLoadOp = wgpu::LoadOp::Clear,
                                                 .depthStoreOp = wgpu::StoreOp::Discard,
                                                 .depthClearValue = 0.0f};  // reverse-Z
    wgpu::RenderPassDescriptor desc{.label = "visibility",
                                    .colorAttachmentCount = 1,
                                    .colorAttachments = &color,
                                    .depthStencilAttachment = &depth,
                                    .timestampWrites = gpuTimer.Begin()};
    wgpu::RenderPassEncoder pass = encoder.BeginRenderPass(&desc);
    pass.SetPipeline(visibilityPipeline);
    pass.SetBindGroup(0, visibilityBindGroup);
    for (const MeshDraw& draw : scene.draws)
      pass.Draw(draw.indexCount, draw.instanceCount, 0, draw.firstInstance);
    pass.End();
  }
  {
    wgpu::RenderPassColorAttachment color{.view = surfaceTexture.texture.CreateView(),
                                          .loadOp = wgpu::LoadOp::Clear,
                                          .storeOp = wgpu::StoreOp::Store};
    wgpu::RenderPassDescriptor desc{.label = "resolve",
                                    .colorAttachmentCount = 1,
                                    .colorAttachments = &color,
                                    .timestampWrites = gpuTimer.End()};
    wgpu::RenderPassEncoder pass = encoder.BeginRenderPass(&desc);
    pass.SetPipeline(resolvePipeline);
    pass.SetBindGroup(0, resolveBindGroup);
    pass.Draw(3);
    pass.End();
  }
  gpuTimer.Resolve(encoder);
  wgpu::CommandBuffer commands = encoder.Finish();
  gpu.Get().GetQueue().Submit(1, &commands);
  gpuTimer.Read();
}

static void Frame() {
  const double start = emscripten_get_now();
  ResizeIfNeeded();
  UpdateBuffers();
  Render();
  cpuTime.Add(emscripten_get_now() - start);

  if (frameTimer.Tick(start)) {
    const SceneStats stats = scene.Stats();
    ShowStats(frameTimer.Fps(), cpuTime.Take(),
              gpuTimer.Supported() ? gpuTimer.TakeAverageMs() : -1.0f, stats.vertices,
              stats.triangles, stats.instances);
  }
}

int main() {
  if (!scene.Load("assets/demo.scene")) return 1;

  instance = wgpu::CreateInstance();

  // adapter と device の取得は非同期なので、コールバックをつないで描画ループに至る
  instance.RequestAdapter(
      nullptr, wgpu::CallbackMode::AllowSpontaneous,
      [](wgpu::RequestAdapterStatus status, wgpu::Adapter result,
         wgpu::StringView message) {
        if (status != wgpu::RequestAdapterStatus::Success) {
          fprintf(stderr, "RequestAdapter failed: %.*s\n",
                  static_cast<i32>(message.length), message.data);
          return;
        }
        adapter = std::move(result);

        wgpu::DeviceDescriptor deviceDesc;
        // GPU 時間の計測用。なくても描画はできるので、対応端末でだけ有効にする
        const wgpu::FeatureName timestampQuery = wgpu::FeatureName::TimestampQuery;
        if (adapter.HasFeature(timestampQuery)) {
          deviceDesc.requiredFeatureCount = 1;
          deviceDesc.requiredFeatures = &timestampQuery;
        }
        deviceDesc.SetUncapturedErrorCallback(
            [](const wgpu::Device&, wgpu::ErrorType, wgpu::StringView message) {
              fprintf(stderr, "WebGPU error: %.*s\n",
                      static_cast<i32>(message.length), message.data);
              emscripten_cancel_main_loop();  // 同じエラーを毎フレーム出さない
            });
        adapter.RequestDevice(
            &deviceDesc, wgpu::CallbackMode::AllowSpontaneous,
            [](wgpu::RequestDeviceStatus status, wgpu::Device result,
               wgpu::StringView message) {
              if (status != wgpu::RequestDeviceStatus::Success) {
                fprintf(stderr, "RequestDevice failed: %.*s\n",
                        static_cast<i32>(message.length), message.data);
                return;
              }
              gpu = GpuDevice(std::move(result));
              Initialize();
              emscripten_set_main_loop(Frame, 0, false);
            });
      });
}
