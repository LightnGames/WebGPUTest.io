// WebAssembly (C++) から WebGPU を呼び出して三角形を 1 つ描画する最小プログラム
#include <cstdio>
#include <utility>

#include <webgpu/webgpu_cpp.h>

static wgpu::Instance instance;
static wgpu::Adapter adapter;
static wgpu::Device device;

static const char* kShader = R"(
struct VertexOut {
  @builtin(position) position : vec4f,
  @location(0) color : vec3f,
};

@vertex fn vs(@builtin(vertex_index) i : u32) -> VertexOut {
  const positions = array(vec2f(0.0, 0.6), vec2f(-0.6, -0.6), vec2f(0.6, -0.6));
  const colors = array(vec3f(1, 0, 0), vec3f(0, 1, 0), vec3f(0, 0, 1));
  return VertexOut(vec4f(positions[i], 0, 1), colors[i]);
}

@fragment fn fs(in : VertexOut) -> @location(0) vec4f {
  return vec4f(in.color, 1);
}
)";

// device の準備ができたら呼ばれる。描画は 1 回だけ行う。
static void Draw() {
  // 1. HTML の <canvas id="canvas"> を描画先にする
  wgpu::EmscriptenSurfaceSourceCanvasHTMLSelector canvas;
  canvas.selector = "#canvas";
  wgpu::SurfaceDescriptor surfaceDesc{.nextInChain = &canvas};
  wgpu::Surface surface = instance.CreateSurface(&surfaceDesc);

  wgpu::SurfaceCapabilities capabilities;
  surface.GetCapabilities(adapter, &capabilities);
  const wgpu::TextureFormat format = capabilities.formats[0];

  wgpu::SurfaceConfiguration config{
      .device = device, .format = format, .width = 512, .height = 512};
  surface.Configure(&config);

  // 2. シェーダーとパイプラインを作る
  wgpu::ShaderSourceWGSL wgsl;
  wgsl.code = kShader;
  wgpu::ShaderModuleDescriptor shaderDesc{.nextInChain = &wgsl};
  wgpu::ShaderModule shader = device.CreateShaderModule(&shaderDesc);

  wgpu::ColorTargetState target{.format = format};
  wgpu::FragmentState fragment{
      .module = shader, .targetCount = 1, .targets = &target};
  wgpu::RenderPipelineDescriptor pipelineDesc{
      .vertex = {.module = shader}, .fragment = &fragment};
  wgpu::RenderPipeline pipeline = device.CreateRenderPipeline(&pipelineDesc);

  // 3. 描画コマンドを記録して GPU に送る
  wgpu::SurfaceTexture surfaceTexture;
  surface.GetCurrentTexture(&surfaceTexture);

  wgpu::RenderPassColorAttachment color{
      .view = surfaceTexture.texture.CreateView(),
      .loadOp = wgpu::LoadOp::Clear,
      .storeOp = wgpu::StoreOp::Store,
      .clearValue = {0.1, 0.1, 0.1, 1.0}};
  wgpu::RenderPassDescriptor passDesc{.colorAttachmentCount = 1,
                                      .colorAttachments = &color};

  wgpu::CommandEncoder encoder = device.CreateCommandEncoder();
  wgpu::RenderPassEncoder pass = encoder.BeginRenderPass(&passDesc);
  pass.SetPipeline(pipeline);
  pass.Draw(3);
  pass.End();
  wgpu::CommandBuffer commands = encoder.Finish();
  device.GetQueue().Submit(1, &commands);
}

int main() {
  instance = wgpu::CreateInstance();

  // adapter と device の取得は非同期なので、コールバックをつないで Draw() に至る
  instance.RequestAdapter(
      nullptr, wgpu::CallbackMode::AllowSpontaneous,
      [](wgpu::RequestAdapterStatus status, wgpu::Adapter result,
         wgpu::StringView message) {
        if (status != wgpu::RequestAdapterStatus::Success) {
          fprintf(stderr, "RequestAdapter failed: %.*s\n",
                  static_cast<int>(message.length), message.data);
          return;
        }
        adapter = std::move(result);

        wgpu::DeviceDescriptor deviceDesc;
        deviceDesc.SetUncapturedErrorCallback(
            [](const wgpu::Device&, wgpu::ErrorType, wgpu::StringView message) {
              fprintf(stderr, "WebGPU error: %.*s\n",
                      static_cast<int>(message.length), message.data);
            });
        adapter.RequestDevice(
            &deviceDesc, wgpu::CallbackMode::AllowSpontaneous,
            [](wgpu::RequestDeviceStatus status, wgpu::Device result,
               wgpu::StringView message) {
              if (status != wgpu::RequestDeviceStatus::Success) {
                fprintf(stderr, "RequestDevice failed: %.*s\n",
                        static_cast<int>(message.length), message.data);
                return;
              }
              device = std::move(result);
              Draw();
            });
      });
}
