// The same shader for GD3D11, which draws with Direct3D 11. Its device is found in the same way as in Post.cpp: a small second device shows
// where OMSetRenderTargets is, and the first call of the game's device gives it away.
//
// GD3D11 has ambient occlusion and smooth edges of its own (key F11), so only the last step is done here: the colors, shadows, clarity,
// sharpness and glow.

#include <Windows.h>
#include <Union/Hook.h>
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <string>
#include "Visuals.h"

namespace ENGINE {

template <class T> static void Drop(T*& p) { if (p) { p->Release(); p = nullptr; } }

static ID3D11DeviceContext* g_context = nullptr;
static ID3D11Device* g_device = nullptr;
static ID3D11DeviceContext1* g_context1 = nullptr;
static ID3DDeviceContextState* g_state = nullptr;
static DWORD g_thread = 0;
static bool g_broken = false, g_ready = false;

typedef void(WINAPI* SetTargetsFn)(ID3D11DeviceContext*, UINT, ID3D11RenderTargetView* const*, ID3D11DepthStencilView*);
static SetTargetsFn Hook_SetTargets = nullptr;
static void WINAPI SetTargets_h(ID3D11DeviceContext* context, UINT n, ID3D11RenderTargetView* const* targets, ID3D11DepthStencilView* depth) {
  if (!g_context && GetCurrentThreadId() == g_thread && context->GetType() == D3D11_DEVICE_CONTEXT_IMMEDIATE) g_context = context;
  Hook_SetTargets(context, n, targets, depth);
}

static bool Fail(const char* what, HRESULT hr) {
  Log("!!! the shader is off: %s (%08lX)", what, hr);
  g_broken = true;
  return false;
}

// true = this is a game with GD3D11
bool Post11_Find() {
  bool found = false;
  for (const char* name : { "g2a_avx2.dll", "g2a_avx.dll", "g2a.dll" }) found = found || GetModuleHandleA(name);
  if (!found) return false;
  g_thread = GetCurrentThreadId();
  HMODULE dll = GetModuleHandleA("d3d11.dll");
  auto create = dll ? (PFN_D3D11_CREATE_DEVICE)GetProcAddress(dll, "D3D11CreateDevice") : nullptr;
  ID3D11Device* device = nullptr;
  ID3D11DeviceContext* context = nullptr;
  const HRESULT hr = create ? create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context) : E_FAIL;
  if (SUCCEEDED(hr)) Hook_SetTargets = *Union::CreateHook((*(void***)context)[33], &SetTargets_h, Union::HookType::Hook_Detours);
  Log("GD3D11, second device: %08lX", hr);
  Drop(context);
  Drop(device);
  return true;
}

// ================================================================ what the shaders need
enum { SMALL, BLUR, FINAL, SHADERS };
static ID3D11PixelShader* g_ps[SHADERS] = {};
static ID3D11VertexShader* g_vs = nullptr;
static ID3D11Buffer* g_numbers = nullptr;
static ID3D11SamplerState* g_sampler = nullptr;
static ID3D11RasterizerState* g_raster = nullptr;
struct Picture11 {
  ID3D11Texture2D* texture = nullptr;
  ID3D11ShaderResourceView* read = nullptr;
  ID3D11RenderTargetView* write = nullptr;
  void Clear() { Drop(read); Drop(write); Drop(texture); }
};
static Picture11 g_copy, g_small[2];
static D3D11_TEXTURE2D_DESC g_size{};

static bool Make(Picture11& p, UINT width, UINT height, DXGI_FORMAT format, const char* what) {
  p.Clear();
  D3D11_TEXTURE2D_DESC d{};
  d.Width = width; d.Height = height; d.MipLevels = d.ArraySize = 1; d.Format = format; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
  HRESULT hr = g_device->CreateTexture2D(&d, nullptr, &p.texture);
  if (SUCCEEDED(hr)) hr = g_device->CreateShaderResourceView(p.texture, nullptr, &p.read);
  if (SUCCEEDED(hr)) hr = g_device->CreateRenderTargetView(p.texture, nullptr, &p.write);
  return SUCCEEDED(hr) || Fail(what, hr);
}

static bool Prepare() {
  if (g_ready) return true;
  g_context->GetDevice(&g_device);
  ID3D11Device1* device1 = nullptr;
  HRESULT hr = g_context->QueryInterface(__uuidof(ID3D11DeviceContext1), (void**)&g_context1);
  if (SUCCEEDED(hr)) hr = g_device->QueryInterface(__uuidof(ID3D11Device1), (void**)&device1);
  // a state of its own for these passes: the one of GD3D11 is put back with one call
  const D3D_FEATURE_LEVEL level = g_device->GetFeatureLevel();
  if (SUCCEEDED(hr)) hr = device1->CreateDeviceContextState((g_device->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED) ? D3D11_1_CREATE_DEVICE_CONTEXT_STATE_SINGLETHREADED : 0, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr, &g_state);
  Drop(device1);
  if (FAILED(hr)) return Fail("Direct3D 11.1", hr);

  HMODULE dll = LoadLibraryA("d3dcompiler_47.dll");
  auto compile = dll ? (pD3DCompile)GetProcAddress(dll, "D3DCompile") : nullptr;
  if (!compile) return Fail("d3dcompiler_47.dll is missing", E_FAIL);
  const std::string source = ShaderSource() + "void VS11(uint i : SV_VertexID, out float2 t : TEXCOORD0, out float4 p : SV_POSITION) { t = float2(i & 1, i >> 1); p = float4(t.x * 2 - 1, 1 - t.y * 2, 0, 1); }\n";
  auto build = [&](const char* entry, const char* target, auto make) {
    ID3DBlob* code = nullptr, * errors = nullptr;
    HRESULT h = compile(source.data(), source.size(), "zVisuals.hlsl", nullptr, nullptr, entry, target, D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
    if (FAILED(h)) Log("%s: %s", entry, errors ? (const char*)errors->GetBufferPointer() : "?");
    else h = make(code->GetBufferPointer(), code->GetBufferSize());
    Drop(code);
    Drop(errors);
    return SUCCEEDED(h) || Fail(entry, h);
  };
  if (!build("VS11", "vs_4_0", [&](const void* c, size_t n) { return g_device->CreateVertexShader(c, n, nullptr, &g_vs); })) return false;
  const char* const names[SHADERS] = { "PS_Small", "PS_Blur", "PS_Final" };
  for (int i = 0; i < SHADERS; i++) if (!build(names[i], "ps_4_0", [&](const void* c, size_t n) { return g_device->CreatePixelShader(c, n, nullptr, &g_ps[i]); })) return false;

  // as many numbers as the shaders know: 128 registers
  D3D11_BUFFER_DESC b{ 128 * 16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
  D3D11_SAMPLER_DESC s{};
  s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; s.ComparisonFunc = D3D11_COMPARISON_NEVER; s.MaxLOD = D3D11_FLOAT32_MAX;
  D3D11_RASTERIZER_DESC r{};
  r.FillMode = D3D11_FILL_SOLID; r.CullMode = D3D11_CULL_NONE;
  hr = g_device->CreateBuffer(&b, nullptr, &g_numbers);
  if (SUCCEEDED(hr)) hr = g_device->CreateSamplerState(&s, &g_sampler);
  if (SUCCEEDED(hr)) hr = g_device->CreateRasterizerState(&r, &g_raster);
  g_ready = SUCCEEDED(hr) || Fail("buffers", hr);
  return g_ready;
}

static void Pass(int shader, const Picture11& from, const Picture11* soft, ID3D11RenderTargetView* to, float stepX = 0, float stepY = 0) {
  D3D11_TEXTURE2D_DESC in{}, out{};
  from.texture->GetDesc(&in);
  ID3D11Resource* target = nullptr;
  to->GetResource(&target);
  ((ID3D11Texture2D*)target)->GetDesc(&out);
  target->Release();
  const float numbers[128 * 4] = { 1.0f / in.Width, 1.0f / in.Height, stepX, stepY, g_set.shadows, g_set.clarity, g_set.sharpness, g_set.colors, g_set.glow, (float)(GetTickCount() / 16 % 64), 0, 0, 0, 0, 0, 0, NightNow() };
  g_context->UpdateSubresource(g_numbers, 0, nullptr, numbers, 0, 0);
  ID3D11ShaderResourceView* none[2] = {}, * read[2] = { from.read, soft ? soft->read : nullptr };
  g_context->PSSetShaderResources(0, 2, none);
  Hook_SetTargets(g_context, 1, &to, nullptr);
  const D3D11_VIEWPORT view = { 0, 0, (float)out.Width, (float)out.Height, 0, 1 };
  g_context->RSSetViewports(1, &view);
  g_context->PSSetShaderResources(0, 2, read);
  g_context->PSSetShader(g_ps[shader], nullptr, 0);
  g_context->Draw(4, 0);
}

void Post11_Late() {
  if (!g_context || g_broken || !Prepare()) return;
  ID3D11RenderTargetView* target = nullptr;
  ID3D11DepthStencilView* depth = nullptr;
  g_context->OMGetRenderTargets(1, &target, &depth);
  Drop(depth);
  if (!target) return;
  ID3D11Resource* resource = nullptr;
  target->GetResource(&resource);
  ID3D11Texture2D* picture = nullptr;
  resource->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&picture);
  Drop(resource);
  D3D11_TEXTURE2D_DESC d{};
  if (picture) picture->GetDesc(&d);
  if (picture && d.Width >= 320 && d.SampleDesc.Count == 1) {
    D3D11_RENDER_TARGET_VIEW_DESC v{};
    target->GetDesc(&v);
    bool fine = true;
    if (d.Width != g_size.Width || d.Height != g_size.Height || d.Format != g_size.Format) {
      Log("picture: %u x %u, format %d, drawn as %d", d.Width, d.Height, d.Format, v.Format);
      fine = Make(g_copy, d.Width, d.Height, v.Format, "copy of the picture") && Make(g_small[0], d.Width / 4, d.Height / 4, DXGI_FORMAT_R8G8B8A8_UNORM, "small picture") && Make(g_small[1], d.Width / 4, d.Height / 4, DXGI_FORMAT_R8G8B8A8_UNORM, "small picture");
      g_size = d;
    }
    if (fine) {
      ID3DDeviceContextState* theirs = nullptr;
      g_context1->SwapDeviceContextState(g_state, &theirs);
      g_context->CopyResource(g_copy.texture, picture);
      g_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
      g_context->RSSetState(g_raster);
      g_context->VSSetShader(g_vs, nullptr, 0);
      g_context->PSSetConstantBuffers(0, 1, &g_numbers);
      ID3D11SamplerState* samplers[2] = { g_sampler, g_sampler };
      g_context->PSSetSamplers(0, 2, samplers);
      Pass(SMALL, g_copy, nullptr, g_small[0].write);
      for (float step : { 1.0f, 2.0f, 3.0f }) {
        Pass(BLUR, g_small[0], nullptr, g_small[1].write, step, 0);
        Pass(BLUR, g_small[1], nullptr, g_small[0].write, 0, step);
      }
      Pass(FINAL, g_copy, &g_small[0], target);
      // nothing of the game's may stay in this state
      g_context->ClearState();
      g_context1->SwapDeviceContextState(theirs, nullptr);
      Drop(theirs);
    }
  }
  Drop(picture);
  Drop(target);
}

} // namespace ENGINE
