// The shader over the world. Gothic draws with Direct3D 7, and most renderers of today translate that to Direct3D 9. This finds that
// device, copies the picture that has been drawn so far and draws it back through the shader. The interface comes later and stays as it is.
//
// The device is found by its functions: a small second device shows where BeginScene and Reset are, and the first call of the game's
// device gives it away. GD3D11 has its own way in Post11.cpp. With the original renderer
// there is no shader, and the game goes on without it.

#include <Windows.h>
#include <Union/Hook.h>
#include <d3d9.h>
#include <d3dcompiler.h>
#include <fstream>
#include <iterator>
#include <string>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>
#include <tlhelp32.h>
#include "Shadow.h"
#include "Scene.h"
#include "Profile.h"
#include "Visuals.h"

namespace ENGINE {

template <class T> static void Drop(T*& p) { if (p) { p->Release(); p = nullptr; } }

static IDirect3DDevice9* g_device = nullptr;
static bool g_searched = false, g_broken = false, g_is11 = false;

static IDirect3DTexture9* g_copy = nullptr, * g_smooth = nullptr, * g_small[2] = {}, * g_corner[2] = {}, * g_ground = nullptr, * g_bottom = nullptr, * g_clouds = nullptr, * g_half = nullptr, * g_noise = nullptr, * g_air = nullptr, * g_fire[2] = {}, * g_meter[2] = {};
// which of the two was written last, and when
static int g_meterNow = 0;
// the pictures so far, one after the other
static IDirect3DTexture9* g_steady[2] = {};
static int g_steadyNow = 0;
static bool g_steadyFull = false;
static ULONGLONG g_meterTime = 0;
// The depth map. A normal one cannot be read, so the game draws into this one instead of its own
static IDirect3DTexture9* g_depth = nullptr;
static IDirect3DSurface9* g_depthSurface = nullptr, * g_gameDepth = nullptr;
static bool g_noDepth = false;
// the shadow map of the sun, for the dust. Belongs to Shadow.cpp
static IDirect3DTexture9* g_sunMap = nullptr, * g_sunMapFar = nullptr;
// With MSAA the game keeps its own depth map, and a copy with one sample for each pixel is made whenever the shaders need it
static IDirect3DSurface9* g_manySamples = nullptr;
static bool IsOurDepth(IDirect3DSurface9* s) { return s && s == (g_manySamples ? g_manySamples : g_depthSurface); }
static IDirect3DVertexShader9* g_vs = nullptr;
// the others besides VS
static const char* const kVertexShaders[] = { "VS", "VS_Shadow", "VS_Grass", "VS_Spark", "VS_Litter", "VS_Falling", "VS_Rock", "VS_Plant", "VS_WorldLeaf", "VS_Wall", "VS_Fall" };
enum { VS_SHADOW, VS_GRASS, VS_SPARK, VS_LITTER, VS_FALLING, VS_ROCK, VS_PLANT, VS_WORLDLEAF, VS_WALL, VS_FALL, MORE_VS };
static IDirect3DVertexShader9* g_moreVs[MORE_VS] = {};
static const char* const kPixelShaders[] = { "PS_Small", "PS_Blur", "PS_Final", "PS_Edges", "PS_Corner", "PS_CornerBlur", "PS_Early", "PS_RayStart", "PS_Ray", "PS_Shade", "PS_Ground", "PS_Water", "PS_Cloud", "PS_Height", "PS_Relief", "PS_Shadow", "PS_Grass", "PS_Half", "PS_ReliefFast", "PS_NoiseMap", "PS_ReliefLit", "PS_Air", "PS_Fire", "PS_Spark", "PS_Meter", "PS_Steady", "PS_Leaf", "PS_Litter", "PS_Fall", "PS_Wall" };
enum { SMALL, BLUR, FINAL, EDGES, CORNER, CORNERBLUR, EARLY, RAYSTART, RAY, SHADE, GROUND, WATER, CLOUD, HEIGHT, RELIEF, SHADOW, GRASS, HALF, RELIEFFAST, NOISEMAP, RELIEFLIT, AIR, FIRE, SPARK, METER, STEADY, LEAF, LITTER, FALL, WALL, SHADERS };
static IDirect3DPixelShader9* g_ps[SHADERS] = {};
static IDirect3DVertexDeclaration9* g_layout = nullptr;
static D3DSURFACE_DESC g_size{};

typedef HRESULT(WINAPI* SetDepthFn)(IDirect3DDevice9*, IDirect3DSurface9*);
static SetDepthFn Hook_SetDepth = nullptr;
static HRESULT WINAPI SetDepth_h(IDirect3DDevice9* device, IDirect3DSurface9* s) { return Hook_SetDepth(device, s && s == g_gameDepth && g_depthSurface ? g_depthSurface : s); }

// the game draws water without a trace in the depth map. While this is on, it leaves one
typedef HRESULT(WINAPI* SetStateFn)(IDirect3DDevice9*, D3DRENDERSTATETYPE, DWORD);
static SetStateFn Hook_SetState = nullptr;
static bool g_leaveDepth = false;
static DWORD g_wantedWrite = 0;
static DWORD GoldenColor(DWORD c);
// Rain leaves no trace in the depth map. Otherwise the shaders take each drop for a thing that hides the light behind it
static bool g_rainNow = false;
static DWORD g_rainWrite = 0;
// The air of the game is as blue as paint. By day it gets the color of real haze, in the evening and at night it stays
void PaleFog(float c[3]) {
  const float l = c[0] * 0.30f + c[1] * 0.59f + c[2] * 0.11f, blue = std::clamp((c[2] - c[0]) / std::max(c[2], 0.02f) * 1.6f, 0.0f, 1.0f), much = 0.62f * blue * std::clamp((l - 0.12f) / 0.15f, 0.0f, 1.0f);
  const float haze[3] = { l * 1.00f, l * 1.08f, l * 1.24f };
  for (int i = 0; i < 3; i++) c[i] = std::min(c[i] + (haze[i] - c[i]) * much, 1.0f);
}
static HRESULT WINAPI SetState_h(IDirect3DDevice9* device, D3DRENDERSTATETYPE state, DWORD value) {
  if (g_rainNow && device == g_device && state == D3DRS_ZWRITEENABLE) { g_rainWrite = value; value = FALSE; }
  if (g_leaveDepth && state == D3DRS_ZWRITEENABLE) { g_wantedWrite = value; value = TRUE; }
  if (state == D3DRS_AMBIENT && device == g_device && g_set.shader && g_set.lamps > 0) value = GoldenColor(value);
  if (state == D3DRS_FOGCOLOR && device == g_device && g_set.shader && !g_is11) {
    float c[3] = { (value >> 16 & 255) / 255.0f, (value >> 8 & 255) / 255.0f, (value & 255) / 255.0f };
    PaleFog(c);
    value = (value & 0xFF000000) | (DWORD)(c[0] * 255 + 0.5f) << 16 | (DWORD)(c[1] * 255 + 0.5f) << 8 | (DWORD)(c[2] * 255 + 0.5f);
  }
  return Hook_SetState(device, state, value);
}

// ================================================================ smoothing over time: each picture is moved by a part of a pixel
typedef HRESULT(WINAPI* SetTransformFn)(IDirect3DDevice9*, D3DTRANSFORMSTATETYPE, const D3DMATRIX*);
static SetTransformFn Hook_SetTransform = nullptr;
static bool g_moving = false;
// while the shadow of a person is drawn
bool g_ownProjection = false;
// in parts of the screen from -1 to 1
static float g_move[2] = {};
static D3DMATRIX g_moved{};
// as the game has set it last
static D3DMATRIX g_plain{};
static bool g_havePlain = false;
static HRESULT WINAPI SetTransform_h(IDirect3DDevice9* device, D3DTRANSFORMSTATETYPE state, const D3DMATRIX* m) {
  // only a camera, and not one that has been read back after it was moved
  if (device != g_device || state != D3DTS_PROJECTION || !m || !memcmp(m, &g_moved, sizeof(g_moved))) return Hook_SetTransform(device, state, m);
  if (m->m[2][3] != 1.0f || m->m[3][3] != 0.0f) { if (!g_ownProjection) g_havePlain = false; return Hook_SetTransform(device, state, m); }
  g_plain = *m;
  g_havePlain = true;
  if (!g_moving) return Hook_SetTransform(device, state, m);
  g_moved = *m;
  g_moved.m[2][0] += g_move[0];
  g_moved.m[2][1] += g_move[1];
  return Hook_SetTransform(device, state, &g_moved);
}
static float Halton(int i, int base) { float f = 1, r = 0; for (; i > 0; i /= base) { f /= base; r += f * (i % base); } return r; }
// the camera of the last picture
static float g_earlier[3][4] = {};
static bool g_steadyOn = false;
static int g_turn = 0;

// ================================================================ relief
// The heights of a texture are made on the graphics card when it is seen for the first time. The renderer may put another picture into
// the same texture later, so they are made again from time to time, one texture in each picture
// source: the texture of the game itself, held as long as its heights are, or its address could belong to something else
struct Heights { IDirect3DTexture9* source = nullptr, * texture = nullptr; UINT width = 0, height = 0; D3DFORMAT format = D3DFMT_UNKNOWN; unsigned seen = 0; bool useless = false; };
static std::unordered_map<IDirect3DTexture9*, Heights> g_heights;
static std::vector<IDirect3DTexture9*> g_wanted;
static unsigned g_picture = 0;
// DXVK takes a new pixel shader together with the fixed way for the vertices. Real Direct3D 9 does not
static bool g_fastRelief = false;
// what a surface looks like from close by: stone, soil, wood, plaster and cloth
static IDirect3DTexture9* g_detail[4] = {};
static bool g_noDetail = false;
static int g_detailKind = -1;
// 1 = the pictures lie in the world, 0 = on the thing
static float g_detailWorld = 0;
// the crown of a tree: its middle, seen from the camera, and its size. Then: a number of its own
static float g_crown[8] = {};
static float g_reliefRows[3][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } };
static float g_reliefDepth = 0, g_reliefSun[4] = { 0, 1, 0, 0 }, g_reliefLamp[4] = { 0, 0, 0, 1 }, g_reliefUp[4] = { 0, 1, 0, 0 };

// which texture of Direct3D belongs to which one of the game
static std::unordered_map<const void*, IDirect3DTexture9*> g_pictures;
static const void* g_pictureNow = nullptr;
static bool g_covered = false, g_turned = false;
void Post_Picture(const void* picture, bool covered, bool turned) { g_pictureNow = picture; g_covered = covered; g_turned = turned; }
bool Post_HasRock() { return g_fastRelief && !g_is11 && !g_broken && g_device && g_vs && g_noise && g_depthSurface && g_set.rocks > 0; }
IDirect3DTexture9* Post_TextureOf(const void* picture, IDirect3DTexture9** heights) {
  const auto it = g_pictures.find(picture);
  if (it == g_pictures.end()) return nullptr;
  // the heights keep a reference on it. Without them it may be gone
  const auto h = g_heights.find(it->second);
  if (h == g_heights.end() || !h->second.source) { g_pictures.erase(it); return nullptr; }
  h->second.seen = g_picture;
  *heights = h->second.texture;
  return it->second;
}
static void DropHeights() {
  g_pictures.clear();
  for (auto& h : g_heights) { Drop(h.second.texture); Drop(h.second.source); }
  g_heights.clear();
  for (auto*& t : g_wanted) Drop(t);
  g_wanted.clear();
}

typedef HRESULT(WINAPI* DrawFn)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);
typedef HRESULT(WINAPI* DrawIndexedFn)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
static DrawFn Hook_Draw = nullptr;
static DrawIndexedFn Hook_DrawIndexed = nullptr;

// What the relief needs differs with the way in which a wall is drawn, and what is drawn without relief needs none of it.
// 0 = as the game wants it, 3 = only sharper, 1 = one texture, 2 = a texture and a light map: walls of caves and houses
struct Change { bool sampler; DWORD slot, state, before; };
static std::vector<Change> g_changes;
static int g_kind = 0;
static void Kind(int kind);
// If the game changes such a setting itself, ours go away first. Or its new value would be replaced by an old one later
typedef HRESULT(WINAPI* SetStageFn)(IDirect3DDevice9*, DWORD, D3DTEXTURESTAGESTATETYPE, DWORD);
typedef HRESULT(WINAPI* SetSamplerFn)(IDirect3DDevice9*, DWORD, D3DSAMPLERSTATETYPE, DWORD);
static SetStageFn Hook_SetStage = nullptr;
static SetSamplerFn Hook_SetSampler = nullptr;
static bool g_ownChange = false;
static HRESULT WINAPI SetStage_h(IDirect3DDevice9* device, DWORD slot, D3DTEXTURESTAGESTATETYPE state, DWORD value) {
  if (g_kind && !g_ownChange && device == g_device) Kind(0);
  return Hook_SetStage(device, slot, state, value);
}
static HRESULT WINAPI SetSampler_h(IDirect3DDevice9* device, DWORD slot, D3DSAMPLERSTATETYPE state, DWORD value) {
  if (g_kind && !g_ownChange && device == g_device) Kind(0);
  return Hook_SetSampler(device, slot, state, value);
}
static void Set(bool sampler, DWORD slot, DWORD state, DWORD value) {
  Change c{ sampler, slot, state, 0 };
  if (sampler) { g_device->GetSamplerState(slot, (D3DSAMPLERSTATETYPE)state, &c.before); if (c.before != value) g_device->SetSamplerState(slot, (D3DSAMPLERSTATETYPE)state, value); }
  else { g_device->GetTextureStageState(slot, (D3DTEXTURESTAGESTATETYPE)state, &c.before); if (c.before != value) g_device->SetTextureStageState(slot, (D3DTEXTURESTAGESTATETYPE)state, value); }
  if (c.before != value) g_changes.push_back(c);
}
static void Kind(int kind) {
  if (kind == g_kind) return;
  struct Own { Own() { g_ownChange = true; } ~Own() { g_ownChange = false; } } own;
  for (auto c = g_changes.rbegin(); c != g_changes.rend(); ++c) {
    if (c->sampler) g_device->SetSamplerState(c->slot, (D3DSAMPLERSTATETYPE)c->state, c->before);
    else g_device->SetTextureStageState(c->slot, (D3DTEXTURESTAGESTATETYPE)c->state, c->before);
  }
  g_changes.clear();
  g_kind = kind;
  if (!kind) return;
  // the game reads its textures in the simplest way, and ground that is seen at a flat angle turns into streaks
  const float closer = -0.35f;
  Set(true, 0, D3DSAMP_MINFILTER, D3DTEXF_ANISOTROPIC);
  Set(true, 0, D3DSAMP_MAXANISOTROPY, 16);
  Set(true, 0, D3DSAMP_MIPMAPLODBIAS, *(const DWORD*)&closer);
  if (kind == 3) return;
  // the place seen from the camera and the normal come as coordinates of textures that are not there
  const DWORD place = kind;
  Set(false, place, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION | place);
  Set(false, place, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
  if (kind == 1) {
    Set(false, 2, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACENORMAL | 2);
    Set(false, 2, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
  }
  for (DWORD s : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) { Set(true, 0, s, D3DTADDRESS_WRAP); Set(true, 1, s, D3DTADDRESS_WRAP); if (kind == 2) Set(true, 2, s, D3DTADDRESS_CLAMP); }
  for (DWORD s : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER }) { Set(true, 1, s, D3DTEXF_LINEAR); if (kind == 2) Set(true, 2, s, s == D3DSAMP_MIPFILTER ? D3DTEXF_NONE : D3DTEXF_LINEAR); }
  Set(true, 1, D3DSAMP_MIPMAPLODBIAS, 0);
}

// the golden ratio: the noise of the next picture lies between that of the ones before
static void SetFrame() {
  const float frame[4] = { g_steadyOn ? fmodf(g_turn * 0.618034f, 1.0f) : 0, g_steadyOn ? 1.0f : 0.0f, 0, 0 };
  g_device->SetPixelShaderConstantF(71, frame, 1);
}
// The shader of the relief has to add the fog by itself. The game changes it between one thing and the next, so it is asked for each drawing:
// with the numbers of an earlier moment, rocks in the distance were black in the red sky of the evening
static void ReliefFog() {
  DWORD fog = 0, color = 0, start = 0, end = 0, way = 0;
  g_device->GetRenderState(D3DRS_RANGEFOGENABLE, &way);
  g_device->GetRenderState(D3DRS_FOGENABLE, &fog);
  g_device->GetRenderState(D3DRS_FOGCOLOR, &color);
  g_device->GetRenderState(D3DRS_FOGSTART, &start);
  g_device->GetRenderState(D3DRS_FOGEND, &end);
  const float numbers[8] = { (color >> 16 & 255) / 255.0f, (color >> 8 & 255) / 255.0f, (color & 255) / 255.0f, fog ? 1.0f : 0.0f, *(float*)&start, *(float*)&end, way ? 1.0f : 0.0f, 0 };
  g_device->SetPixelShaderConstantF(60, numbers, 2);
  SetFrame();
}

static void SetDetail() {
  IDirect3DTexture9* const picture = g_detailKind >= 0 ? g_detail[g_detailKind] : nullptr;
  const float strength[4] = { picture ? g_set.detail : 0, g_detailWorld, 0, g_turned ? 1.0f : 0.0f };
  g_device->SetPixelShaderConstantF(74, strength, 1);
  if (picture) g_device->SetTexture(5, picture);
}

// Plants get their corners moved by the wind. Direct3D would do the light, so the shader has to do that as well
static bool g_plant = false;
static float g_plantNumbers[8] = {};
bool Post_OwnWind() { return g_fastRelief && !g_is11 && !g_broken && g_device && g_vs && g_noise; }
void Post_Plant(const float at[4], float much, bool tree) {
  g_plant = at && Post_OwnWind();
  if (!g_plant) return;
  memcpy(g_plantNumbers, at, 16);
  g_plantNumbers[4] = std::min(g_set.wind, 2.0f); g_plantNumbers[5] = much; g_plantNumbers[6] = tree ? 1.0f : 0.0f; g_plantNumbers[7] = 0;
}
// once in each picture, before the world is drawn
static void PreparePlants(const Place& place) {
  g_device->SetTexture(D3DVERTEXTEXTURESAMPLER0, g_noise);
  for (auto a : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) g_device->SetSamplerState(D3DVERTEXTEXTURESAMPLER0, a, D3DTADDRESS_WRAP);
  for (auto a : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER }) g_device->SetSamplerState(D3DVERTEXTEXTURESAMPLER0, a, D3DTEXF_LINEAR);
  g_device->SetSamplerState(D3DVERTEXTEXTURESAMPLER0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
  g_device->SetVertexShaderConstantF(33, place.world[0], 8);
  float feet[8][4] = {}, speed[8] = {};
  const float at[3] = { place.world[0][3], place.world[1][3], place.world[2][3] };
  Scene_Feet(at, feet, speed);
  g_device->SetVertexShaderConstantF(100, feet[0], 8);
  float light[2][4] = {};
  Scene_Light(light[0], light[1]);
  g_device->SetVertexShaderConstantF(124, light[0], 2);
}
static bool PlantShader(DWORD fvf, bool leaf) {
  const bool thing = fvf == (D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX1);
  if (!thing && fvf != (D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1)) return false;
  D3DMATRIX w, v, p;
  g_device->GetTransform(D3DTS_WORLD, &w);
  g_device->GetTransform(D3DTS_VIEW, &v);
  g_device->GetTransform(D3DTS_PROJECTION, &p);
  float n[22][4] = {};
  memcpy(n[0], g_plantNumbers, 32);
  n[1][3] = leaf ? 1.0f : 0.0f;
  for (int c = 0; c < 3; c++) for (int r = 0; r < 4; r++) for (int k = 0; k < 4; k++) n[2 + c][r] += w.m[r][k] * v.m[k][c];
  for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) n[5 + c][r] = p.m[r][c];
  UINT count = 9;
  if (thing) {
    count = 22;
    DWORD ambient = 0;
    D3DMATERIAL9 m{};
    g_device->GetRenderState(D3DRS_AMBIENT, &ambient);
    g_device->GetMaterial(&m);
    const float dark[3] = { (ambient >> 16 & 255) / 255.0f, (ambient >> 8 & 255) / 255.0f, (ambient & 255) / 255.0f };
    float sum[3] = { m.Emissive.r + m.Ambient.r * dark[0], m.Emissive.g + m.Ambient.g * dark[1], m.Emissive.b + m.Ambient.b * dark[2] };
    for (int i = 0; i < 4; i++) n[10 + i * 3][3] = -1;
    int used = 0;
    for (DWORD i = 0; i < 8 && used < 4; i++) {
      BOOL on = FALSE;
      D3DLIGHT9 l{};
      if (FAILED(g_device->GetLightEnable(i, &on)) || !on || FAILED(g_device->GetLight(i, &l))) continue;
      float* a = n[10 + used * 3], * b = n[11 + used * 3], * c = n[12 + used * 3];
      const bool far_ = l.Type == D3DLIGHT_DIRECTIONAL;
      const D3DVECTOR& at = far_ ? l.Direction : l.Position;
      // lights are given in the world of Direct3D, which is not that of the game
      const float length_ = far_ ? std::max(sqrtf(at.x * at.x + at.y * at.y + at.z * at.z), 0.001f) : 1;
      const float q[4] = { at.x / length_, at.y / length_, at.z / length_, far_ ? 0.0f : 1.0f };
      for (int k = 0; k < 3; k++) a[k] = q[0] * v.m[0][k] + q[1] * v.m[1][k] + q[2] * v.m[2][k] + q[3] * v.m[3][k];
      a[3] = far_ ? 1.0f : 0.0f;
      b[0] = l.Diffuse.r * m.Diffuse.r; b[1] = l.Diffuse.g * m.Diffuse.g; b[2] = l.Diffuse.b * m.Diffuse.b; b[3] = l.Range;
      c[0] = l.Attenuation0; c[1] = l.Attenuation1; c[2] = l.Attenuation2;
      sum[0] += l.Ambient.r * m.Ambient.r; sum[1] += l.Ambient.g * m.Ambient.g; sum[2] += l.Ambient.b * m.Ambient.b;
      used++;
    }
    for (int k = 0; k < 3; k++) n[9][k] = sum[k];
    n[9][3] = m.Diffuse.a;
  }
  g_device->SetVertexShaderConstantF(150, n[0], count);
  g_device->SetVertexShader(g_moreVs[thing ? VS_PLANT : VS_WORLDLEAF]);
  return true;
}

float Post_WallPicture(IDirect3DTexture9* picture, bool turned, int grain) {
  D3DSURFACE_DESC d{};
  picture->GetLevelDesc(0, &d);
  const float size[4] = { (float)std::clamp<UINT>(std::max(d.Width, d.Height), 16, 512), 0, 0, 0 }, detail[4] = { g_detail[grain] ? g_set.detail : 0, grain == 2 ? 2.0f : 1.0f, 0, turned ? 1.0f : 0.0f };
  g_device->SetPixelShaderConstantF(62, size, 1);
  g_device->SetPixelShaderConstantF(74, detail, 1);
  if (g_detail[grain]) g_device->SetTexture(5, g_detail[grain]);
  return size[0];
}
// Cliffs are drawn by the shader of the relief, with the numbers that the ground of the world had in this picture
static float g_worldGloss = 0, g_worldWet = 0;
void Post_Cliff(const Place& place) {
  float numbers[16] = { 1.9f * g_set.relief, 2600, g_worldGloss, g_worldWet };
  memcpy(numbers + 4, g_reliefSun, 16); memcpy(numbers + 8, g_reliefLamp, 16); memcpy(numbers + 12, g_reliefUp, 12);
  const float fog[8] = { place.above[0], place.above[1], place.above[2], 1, place.sea[1], place.sea[2], 1, 0 };
  g_device->SetPixelShaderConstantF(0, numbers, 4);
  g_device->SetPixelShaderConstantF(60, fog, 2);
  g_device->SetPixelShaderConstantF(72, g_crown, 2);
}
void Post_CliffEnd(const View& eye) { g_device->SetPixelShaderConstantF(3, &eye.nearest, 1); }
// true: the shader is set, and the drawing has to be followed by ReliefOff
static bool g_putPlant = false;
// what the game wanted: does it write distances
static DWORD g_putDepth = TRUE;
static IDirect3DBaseTexture9* g_put[3] = {};
static int g_putCount = 0;
static bool ReliefOn() {
  DWORD blend = 0, test = 0, op = 0, next = 0, last = 0, fvf = 0;
  g_device->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
  g_device->GetRenderState(D3DRS_ALPHATESTENABLE, &test);
  g_device->GetTextureStageState(0, D3DTSS_COLOROP, &op);
  g_device->GetTextureStageState(1, D3DTSS_COLOROP, &next);
  g_device->GetTextureStageState(2, D3DTSS_COLOROP, &last);
  g_device->GetFVF(&fvf);
  // solid, and one of two ways: picture x light, or (light map + light) x picture
  int kind = 0;
  bool leaf = false;
  if (test && g_fastRelief && (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZ && op == D3DTOP_MODULATE && next == D3DTOP_DISABLE) { kind = 1; leaf = true; }
  if (!blend && !test && (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZ) {
    if (op == D3DTOP_MODULATE && next == D3DTOP_DISABLE) kind = 1;
    else if (g_fastRelief && op == D3DTOP_ADD && next == D3DTOP_MODULATE && last == D3DTOP_DISABLE && (fvf & D3DFVF_TEXCOUNT_MASK) == D3DFVF_TEX2) kind = 2;
  }
  IDirect3DPixelShader9* shader = nullptr;
  if (kind) g_device->GetPixelShader(&shader);
  if (shader) { shader->Release(); kind = 0; }
  IDirect3DBaseTexture9* base = nullptr;
  if (kind) g_device->GetTexture(kind - 1, &base);
  bool on = false;
  if (base && base->GetType() == D3DRTYPE_TEXTURE) {
    auto* texture = (IDirect3DTexture9*)base;
    if (leaf) {
      Kind(1);
      g_putCount = 0;
      g_device->SetPixelShader(g_ps[LEAF]);
      ReliefFog();
      // trees are mixed with what is behind them: their edges are soft already
      const float edge[4] = { 0, 0, blend ? 0.0f : 1.0f, 0 };
      g_device->SetPixelShaderConstantF(74, edge, 1);
      g_putPlant = g_plant && PlantShader(fvf, true);
      if (g_plant) { g_device->GetRenderState(D3DRS_ZWRITEENABLE, &g_putDepth); if (!g_putDepth) Hook_SetState(g_device, D3DRS_ZWRITEENABLE, TRUE); }
      base->Release();
      return true;
    }
    D3DSURFACE_DESC d{};
    texture->GetLevelDesc(0, &d);
    Heights& h = g_heights[texture];
    if (!h.source) { texture->AddRef(); h.source = texture; }
    if (g_pictureNow) g_pictures[g_pictureNow] = texture;
    if (!h.texture || h.width != d.Width || h.height != d.Height || h.format != d.Format) {
      if (!h.useless && g_wanted.size() < 64) {
        bool waits = false;
        for (auto* t : g_wanted) waits |= t == texture;
        if (!waits) { texture->AddRef(); g_wanted.push_back(texture); }
      }
    }
    else if (g_covered) h.seen = g_picture;
    else {
      on = true;
      Kind(kind);
      g_putCount = kind + 1;
      for (int i = 0; i < g_putCount; i++) g_device->GetTexture(i, &g_put[i]);
      if (kind == 2) { g_device->SetTexture(2, g_put[0]); g_device->SetTexture(0, texture); }
      g_device->SetTexture(1, h.texture);
      g_device->SetPixelShader(g_ps[kind == 2 ? RELIEFLIT : g_fastRelief ? RELIEFFAST : RELIEF]);
      const float size[4] = { (float)std::clamp<UINT>(std::max(d.Width, d.Height), 16, 512), 0, 0, 0 };
      if (g_fastRelief) { g_device->SetPixelShaderConstantF(62, size, 1); ReliefFog(); SetDetail(); }
      // the trunk of a tree leans with it
      g_putPlant = g_plant && kind == 1 && (fvf & D3DFVF_NORMAL) && PlantShader(fvf, false);
    }
    h.seen = g_picture;
  }
  if (base) base->Release();
  if (!on) Kind(3);
  return on;
}
static void ReliefOff() {
  if (!g_putDepth) { Hook_SetState(g_device, D3DRS_ZWRITEENABLE, FALSE); g_putDepth = TRUE; }
  if (g_putPlant) { g_device->SetVertexShader(nullptr); g_putPlant = false; }
  g_device->SetPixelShader(nullptr);
  for (int i = 0; i < g_putCount; i++) { g_device->SetTexture(i, g_put[i]); if (g_put[i]) g_put[i]->Release(); g_put[i] = nullptr; }
  g_putCount = 0;
}
static const Place* g_person = nullptr;

void Post_Person(bool on, const Place* place) { g_person = on && !g_is11 && !g_broken && g_device && g_vs ? place : nullptr; }
static HRESULT WINAPI Draw_h(IDirect3DDevice9* device, D3DPRIMITIVETYPE type, UINT start, UINT count) {
  const bool on = g_reliefDepth > 0 && device == g_device && ReliefOn();
  const HRESULT hr = Hook_Draw(device, type, start, count);
  if (on) ReliefOff();
  if (g_person && device == g_device && Shadow_PersonBegin(device, *g_person)) { Hook_Draw(device, type, start, count); Shadow_PersonEnd(device); }
  return hr;
}
static HRESULT WINAPI DrawIndexed_h(IDirect3DDevice9* device, D3DPRIMITIVETYPE type, INT base, UINT lowest, UINT vertices, UINT start, UINT count) {
  const bool on = g_reliefDepth > 0 && device == g_device && ReliefOn();
  const HRESULT hr = Hook_DrawIndexed(device, type, base, lowest, vertices, start, count);
  if (on) ReliefOff();
  if (g_person && device == g_device && Shadow_PersonBegin(device, *g_person)) { Hook_DrawIndexed(device, type, base, lowest, vertices, start, count); Shadow_PersonEnd(device); }
  return hr;
}
void Post_ReliefLight(const float sun[4], const float lamp[4], const float up[4]) {
  memcpy(g_reliefUp, up, 16);
  memcpy(g_reliefSun, sun, 16); memcpy(g_reliefLamp, lamp, 16); }
void Post_World(const Place& place) {
  if (Post_OwnWind()) PreparePlants(place);
  memcpy(g_reliefRows, place.world, 48);
  if (g_device && !g_is11 && !g_broken && g_vs && g_set.detail > 0) for (int i = 0; i < 4; i++) if (!g_detail[i] && !g_noDetail) { const char name[] = { 'D', 'E', 'T', 'A', 'I', 'L', (char)('0' + i), 0 }; g_detail[i] = Painted(g_device, name); g_noDetail |= !g_detail[i]; }
}
void Post_Detail(int kind, bool world) { g_detailKind = kind; g_detailWorld = kind == 2 ? 2.0f : world ? 1.0f : 0.0f; }
void Post_Crown(const float* crown) { if (crown) memcpy(g_crown, crown, 32); else memset(g_crown, 0, 32); }
void Post_Relief(float depth, float gloss, float wet) {
  if (g_is11 || g_broken || !g_device || !g_vs || !g_depthSurface) depth = 0;
  const bool was = g_reliefDepth > 0, on = depth > 0;
  g_reliefDepth = depth;
  // only the world has pictures
  if (on && g_pictureNow) { g_worldGloss = gloss; g_worldWet = wet; }
  if (on) {
    const float numbers[16] = { depth, 2600, gloss, wet, g_reliefSun[0], g_reliefSun[1], g_reliefSun[2], g_reliefSun[3], g_reliefLamp[0], g_reliefLamp[1], g_reliefLamp[2], g_reliefLamp[3], g_reliefUp[0], g_reliefUp[1], g_reliefUp[2], 0 };
    g_device->SetPixelShaderConstantF(0, numbers, 4);
    g_device->SetPixelShaderConstantF(33, g_reliefRows[0], 3);
    g_device->SetPixelShaderConstantF(72, g_crown, 2);
    if (!was) {
      for (auto a : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) g_device->SetSamplerState(5, a, D3DTADDRESS_WRAP);
      for (auto a : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER }) g_device->SetSamplerState(5, a, D3DTEXF_LINEAR);
    }
  }
  if (!on && was) Kind(0);
}

// People and things get their light from Direct3D, partly without our shader. Red lamps are made golden there as well (see Golden in the shader)
typedef HRESULT(WINAPI* SetLightFn)(IDirect3DDevice9*, DWORD, const D3DLIGHT9*);
typedef HRESULT(WINAPI* SetMaterialFn)(IDirect3DDevice9*, const D3DMATERIAL9*);
static SetLightFn Hook_SetLight = nullptr;
static SetMaterialFn Hook_SetMaterial = nullptr;
static void Golden(D3DCOLORVALUE& c) {
  const float red = std::clamp((c.r - 3 * std::max(c.b, c.g * 0.45f)) / std::max(c.r, 0.02f) * 2.5f, 0.0f, 1.0f);
  c.g += (std::max(c.g, c.r * 0.52f) - c.g) * red;
  c.b += (std::max(c.b, c.r * 0.17f) - c.b) * red;
  c.r *= 1 - 0.10f * red;
}
static DWORD GoldenColor(DWORD c) {
  D3DCOLORVALUE v{ (c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f, 1 };
  Golden(v);
  return (c & 0xFF000000) | (DWORD)(v.r * 255 + 0.5f) << 16 | (DWORD)(v.g * 255 + 0.5f) << 8 | (DWORD)(v.b * 255 + 0.5f);
}
static bool IsGolden(IDirect3DDevice9* device) { return device == g_device && g_set.shader && g_set.lamps > 0; }
static HRESULT WINAPI SetLight_h(IDirect3DDevice9* device, DWORD index, const D3DLIGHT9* light) {
  if (!light || !IsGolden(device)) return Hook_SetLight(device, index, light);
  D3DLIGHT9 l = *light;
  Golden(l.Diffuse);
  Golden(l.Ambient);
  return Hook_SetLight(device, index, &l);
}
static HRESULT WINAPI SetMaterial_h(IDirect3DDevice9* device, const D3DMATERIAL9* material) {
  if (!material || !IsGolden(device)) return Hook_SetMaterial(device, material);
  D3DMATERIAL9 m = *material;
  Golden(m.Ambient);
  Golden(m.Emissive);
  return Hook_SetMaterial(device, &m);
}

static void DropTextures() {
  if (g_depthSurface && g_device) {
    IDirect3DSurface9* now = nullptr;
    g_device->GetDepthStencilSurface(&now);
    if (now == g_depthSurface) Hook_SetDepth(g_device, g_gameDepth);
    Drop(now);
  }
  Drop(g_depthSurface);
  Drop(g_depth);
  Drop(g_gameDepth);
  Drop(g_manySamples);
  for (auto t : { &g_copy, &g_smooth, &g_small[0], &g_small[1], &g_corner[0], &g_corner[1], &g_ground, &g_bottom, &g_clouds, &g_half, &g_noise, &g_air, &g_fire[0], &g_fire[1], &g_meter[0], &g_meter[1], &g_steady[0], &g_steady[1], &g_detail[0], &g_detail[1], &g_detail[2], &g_detail[3] }) Drop(*t);
  g_size = {};
  DropHeights();
  Shadow_Drop();
  Grass_Drop();
  Litter_Drop();
  Rock_Drop();
  Sparks_Drop();
  g_sunMap = g_sunMapFar = nullptr;
  Profile_Drop();
}

typedef HRESULT(WINAPI* SceneFn)(IDirect3DDevice9*);
typedef HRESULT(WINAPI* ResetFn)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
typedef HRESULT(WINAPI* ResetExFn)(IDirect3DDevice9Ex*, D3DPRESENT_PARAMETERS*, D3DDISPLAYMODEEX*);
static SceneFn Hook_BeginScene = nullptr;
static ResetFn Hook_Reset = nullptr;
static ResetExFn Hook_ResetEx = nullptr;

static HRESULT WINAPI BeginScene_h(IDirect3DDevice9* device) {
  if (g_device != device) { DropTextures(); Drop(g_vs); for (auto& v : g_moreVs) Drop(v); Drop(g_layout); for (auto& p : g_ps) Drop(p); g_device = device; }
  return Hook_BeginScene(device);
}
// textures in video memory have to be gone before the device can change its size
static HRESULT WINAPI Reset_h(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* p) { if (device == g_device) DropTextures(); return Hook_Reset(device, p); }
static HRESULT WINAPI ResetEx_h(IDirect3DDevice9Ex* device, D3DPRESENT_PARAMETERS* p, D3DDISPLAYMODEEX* m) { if (device == g_device) DropTextures(); return Hook_ResetEx(device, p, m); }

static void FindDevice() {
  g_searched = true;
  if ((g_is11 = Post11_Find())) return;
  HMODULE owner = nullptr;
  std::string name;
  HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
  MODULEENTRY32 m{ sizeof(m) };
  // the renderer's own one before the one of Windows
  for (BOOL ok = Module32First(list, &m); ok; ok = Module32Next(list, &m)) {
    if (!GetProcAddress(m.hModule, "Direct3DCreate9")) continue;
    if (!owner || _stricmp(m.szModule, "d3d9.dll") != 0) { owner = m.hModule; name = m.szModule; }
  }
  CloseHandle(list);
  if (!owner) { Log("no Direct3D 9 here: no shader. The light of the nights works anyway"); return; }

  auto create = (IDirect3D9*(WINAPI*)(UINT))GetProcAddress(owner, "Direct3DCreate9");
  IDirect3D9* d3d = create(D3D_SDK_VERSION);
  HWND window = CreateWindowExA(0, "STATIC", "", WS_POPUP, 0, 0, 16, 16, nullptr, nullptr, nullptr, nullptr);
  D3DPRESENT_PARAMETERS p{};
  p.Windowed = TRUE; p.SwapEffect = D3DSWAPEFFECT_DISCARD; p.hDeviceWindow = window; p.BackBufferWidth = p.BackBufferHeight = 16; p.BackBufferFormat = D3DFMT_X8R8G8B8;
  IDirect3DDevice9* device = nullptr;
  HRESULT hr = d3d ? d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE | D3DCREATE_NOWINDOWCHANGES, &p, &device) : E_FAIL;
  if (SUCCEEDED(hr)) {
    void** f = *(void***)device;
    auto hook = [](void* at, auto* to) { return *Union::CreateHook(at, to, Union::HookType::Hook_Detours); };
    Hook_Reset = hook(f[16], &Reset_h);
    Hook_BeginScene = hook(f[41], &BeginScene_h);
    Hook_SetDepth = hook(f[39], &SetDepth_h);
    Hook_SetState = hook(f[57], &SetState_h);
    Hook_SetTransform = hook(f[44], &SetTransform_h);
    Hook_Draw = hook(f[81], &Draw_h);
    Hook_SetLight = hook(f[51], &SetLight_h);
    Hook_SetMaterial = hook(f[49], &SetMaterial_h);
    Hook_SetStage = hook(f[67], &SetStage_h);
    Hook_SetSampler = hook(f[69], &SetSampler_h);
    Hook_DrawIndexed = hook(f[82], &DrawIndexed_h);
    IDirect3DDevice9Ex* ex = nullptr;
    if (SUCCEEDED(device->QueryInterface(__uuidof(IDirect3DDevice9Ex), (void**)&ex))) { Hook_ResetEx = hook((*(void***)ex)[132], &ResetEx_h); ex->Release(); }
  }
  Log("Direct3D 9 is in %s, second device: %08lX", name.c_str(), hr);
  g_fastRelief = _strnicmp(name.c_str(), "dxvk", 4) == 0 && GetEnvironmentVariableA("ZVISUALS_SLOW", nullptr, 0) == 0;
  Drop(device);
  Drop(d3d);
  DestroyWindow(window);
}

static bool Fail(const char* what, HRESULT hr) {
  Log("!!! the shader is off: %s (%08lX)", what, hr);
  g_broken = true;
  return false;
}

std::string ShaderSource() {
  char exe[MAX_PATH] = {};
  GetModuleFileNameA(nullptr, exe, MAX_PATH);
  HMODULE module = nullptr;
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&ShaderSource, &module);
  // 10 = RT_RCDATA
  const HRSRC found = FindResourceA(module, "SHADER", MAKEINTRESOURCEA(10));
  const HGLOBAL loaded = found ? LoadResource(module, found) : nullptr;
  std::string path = exe, source;
  if (loaded) source.assign((const char*)LockResource(loaded), SizeofResource(module, found));
  path = path.substr(0, path.find_last_of("/\\") + 1) + "zVisuals.hlsl";
  std::ifstream file(path, std::ios::binary);
  if (file) { source.assign(std::istreambuf_iterator<char>(file), {}); Log("shader from %s", path.c_str()); }
  return source;
}

// Compiling takes up to fifteen seconds on one core. Several threads do it while the game starts, and the result is kept in a file, so that
// from the second start on nothing has to be compiled at all
struct Code { std::vector<BYTE> bytes; HRESULT hr = E_FAIL; std::string errors; };
static const int kAll = SHADERS + 1 + MORE_VS;
static Code g_code[kAll];
static HANDLE g_compiler = nullptr;
static std::string g_vertexSource;
static std::string g_source;
static pD3DCompile g_compile = nullptr;
static volatile LONG g_nextCode = -1;

static std::string CachePath() {
  char exe[MAX_PATH] = {};
  GetModuleFileNameA(nullptr, exe, MAX_PATH);
  const std::string s = exe;
  return s.substr(0, s.find_last_of("/\\") + 1) + "zVisuals.cache";
}
// FNV-1a over everything that the compiler sees
static unsigned long long Fingerprint() {
  unsigned long long h = 14695981039346656037ull;
  auto add = [&](const char* p, size_t n) { for (size_t i = 0; i < n; i++) h = (h ^ (BYTE)p[i]) * 1099511628211ull; };
  add(g_source.data(), g_source.size());
  for (const char* n : kPixelShaders) add(n, strlen(n) + 1);
  for (const char* n : kVertexShaders) add(n, strlen(n) + 1);
  return h;
}
static bool ReadCache(unsigned long long key) {
  std::ifstream in(CachePath(), std::ios::binary);
  unsigned long long found = 0;
  if (!in.read((char*)&found, sizeof(found)) || found != key) return false;
  for (Code& c : g_code) {
    unsigned size = 0;
    if (!in.read((char*)&size, sizeof(size)) || size < 8 || size > 1 << 20) return false;
    c.bytes.resize(size);
    if (!in.read((char*)c.bytes.data(), size)) return false;
    c.hr = S_OK;
  }
  return true;
}
static void WriteCache(unsigned long long key) {
  for (const Code& c : g_code) if (FAILED(c.hr)) return;
  std::ofstream out(CachePath(), std::ios::binary | std::ios::trunc);
  out.write((const char*)&key, sizeof(key));
  for (const Code& c : g_code) {
    const unsigned size = (unsigned)c.bytes.size();
    out.write((const char*)&size, sizeof(size));
    out.write((const char*)c.bytes.data(), size);
  }
}
static DWORD WINAPI CompileSome(void*) {
  for (LONG i; (i = InterlockedIncrement(&g_nextCode)) < kAll;) {
    Code& c = g_code[i];
    ID3DBlob* blob = nullptr, * errors = nullptr;
    const std::string& source = i < SHADERS ? g_source : g_vertexSource;
    c.hr = g_compile(source.data(), source.size(), "zVisuals.hlsl", nullptr, nullptr, i < SHADERS ? kPixelShaders[i] : kVertexShaders[i - SHADERS], i == RELIEF ? "ps_2_a" : i < SHADERS ? "ps_3_0" : "vs_3_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &errors);
    if (SUCCEEDED(c.hr) && blob) c.bytes.assign((BYTE*)blob->GetBufferPointer(), (BYTE*)blob->GetBufferPointer() + blob->GetBufferSize());
    if (FAILED(c.hr) && errors) c.errors = (const char*)errors->GetBufferPointer();
    Drop(blob);
    Drop(errors);
  }
  return 0;
}
static DWORD WINAPI CompileAll(void*) {
  const ULONGLONG start = GetTickCount64();
  g_source = ShaderSource();
  // the first four textures of a vertex shader have other numbers
  g_vertexSource = "#define VERTEX\n" + g_source;
  const unsigned long long key = Fingerprint();
  if (ReadCache(key)) { Log("shaders: from the file, %u ms", (unsigned)(GetTickCount64() - start)); return 0; }
  HMODULE dll = LoadLibraryA("d3dcompiler_47.dll");
  g_compile = dll ? (pD3DCompile)GetProcAddress(dll, "D3DCompile") : nullptr;
  if (!g_compile) { for (Code& c : g_code) { c.hr = E_FAIL; c.errors = "d3dcompiler_47.dll is missing"; } return 0; }
  SYSTEM_INFO info{};
  GetSystemInfo(&info);
  const int count = std::clamp((int)info.dwNumberOfProcessors - 2, 1, 8);
  HANDLE threads[8] = {};
  for (int i = 0; i < count; i++) threads[i] = CreateThread(nullptr, 16 << 20, CompileSome, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
  for (int i = 0; i < count; i++) if (threads[i]) { WaitForSingleObject(threads[i], INFINITE); CloseHandle(threads[i]); }
  // what no thread could be made for
  CompileSome(nullptr);
  WriteCache(key);
  Log("shaders: compiled by %d threads, %u ms", count, (unsigned)(GetTickCount64() - start));
  return 0;
}
void Post_Start() { g_compiler = CreateThread(nullptr, 16 << 20, CompileAll, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr); }

static bool Compile() {
  if (g_compiler) { WaitForSingleObject(g_compiler, INFINITE); CloseHandle(g_compiler); g_compiler = nullptr; }
  for (int i = 0; i < kAll; i++) {
    Code& c = g_code[i];
    HRESULT hr = c.hr;
    if (FAILED(hr)) Log("%s: %s", i < SHADERS ? kPixelShaders[i] : kVertexShaders[i - SHADERS], c.errors.c_str());
    else if (i < SHADERS) hr = g_device->CreatePixelShader((const DWORD*)c.bytes.data(), &g_ps[i]);
    else hr = g_device->CreateVertexShader((const DWORD*)c.bytes.data(), i == SHADERS ? &g_vs : &g_moreVs[i - SHADERS - 1]);
    if (FAILED(hr)) return Fail("compile", hr);
  }
  const D3DVERTEXELEMENT9 layout[] = { { 0, 0, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 16, D3DDECLTYPE_FLOAT2, 0, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
  const HRESULT hr = g_device->CreateVertexDeclaration(layout, &g_layout);
  return SUCCEEDED(hr) || Fail("vertex layout", hr);
}

// the picture of a texture. Its texture keeps it alive
static IDirect3DSurface9* Top(IDirect3DTexture9* t) { IDirect3DSurface9* s = nullptr; if (SUCCEEDED(t->GetSurfaceLevel(0, &s))) s->Release(); return s; }

static bool MakeTextures(const D3DSURFACE_DESC& d) {
  if (g_copy && d.Width == g_size.Width && d.Height == g_size.Height && d.Format == g_size.Format) return true;
  DropTextures();
  HRESULT hr = g_device->CreateTexture(d.Width, d.Height, 1, D3DUSAGE_RENDERTARGET, d.Format, D3DPOOL_DEFAULT, &g_copy, nullptr);
  if (FAILED(hr)) return Fail("copy of the picture", hr);
  if (FAILED(hr = g_device->CreateTexture(d.Width, d.Height, 1, D3DUSAGE_RENDERTARGET, d.Format, D3DPOOL_DEFAULT, &g_smooth, nullptr))) return Fail("picture with smooth edges", hr);
  if (FAILED(hr = g_device->CreateTexture(d.Width, d.Height, 1, D3DUSAGE_RENDERTARGET, d.Format, D3DPOOL_DEFAULT, &g_bottom, nullptr))) return Fail("ground under water", hr);
  if (FAILED(hr = g_device->CreateTexture(d.Width, d.Height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R32F, D3DPOOL_DEFAULT, &g_ground, nullptr))) return Fail("distances", hr);
  if (FAILED(hr = g_device->CreateTexture(d.Width / 2, d.Height / 2, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &g_air, nullptr))) return Fail("air", hr);
  if (FAILED(hr = g_device->CreateTexture(d.Width / 2, d.Height / 2, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &g_half, nullptr))) return Fail("half size", hr);
  if (FAILED(hr = g_device->CreateTexture(d.Width / 2, d.Height / 2, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &g_clouds, nullptr))) return Fail("clouds", hr);
  for (auto& t : g_fire) if (FAILED(hr = g_device->CreateTexture(d.Width / 2, d.Height / 2, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &t, nullptr))) return Fail("shadows of fires", hr);
  for (auto& t : g_steady) if (FAILED(hr = g_device->CreateTexture(d.Width, d.Height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &t, nullptr))) return Fail("smoothing over time", hr);
  g_steadyFull = false;
  for (auto& t : g_meter) if (FAILED(hr = g_device->CreateTexture(1, 1, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &t, nullptr))) return Fail("meter", hr);
    else g_device->ColorFill(Top(t), nullptr, 0);
  for (auto& t : g_corner) if (FAILED(hr = g_device->CreateTexture(d.Width / 2, d.Height / 2, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &t, nullptr))) return Fail("shade", hr);
  for (auto& t : g_small) if (FAILED(hr = g_device->CreateTexture(d.Width / 4, d.Height / 4, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &t, nullptr))) return Fail("small picture", hr);
  g_size = d;
  Log("picture: %u x %u, format %d, samples %d", d.Width, d.Height, d.Format, d.MultiSampleType);
  return true;
}

// width, height, number of levels, then all levels as DXT5
IDirect3DTexture9* Painted(IDirect3DDevice9* device, const char* name) {
  HMODULE module = nullptr;
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&Painted, &module);
  // 10 = RT_RCDATA
  const HRSRC found = FindResourceA(module, name, MAKEINTRESOURCEA(10));
  const HGLOBAL loaded = found ? LoadResource(module, found) : nullptr;
  const unsigned* head = loaded ? (const unsigned*)LockResource(loaded) : nullptr;
  // by way of a texture in memory: one in video memory cannot be written directly
  IDirect3DTexture9* memory = nullptr, * texture = nullptr;
  if (head && SUCCEEDED(device->CreateTexture(head[0], head[1], head[2], 0, D3DFMT_DXT5, D3DPOOL_SYSTEMMEM, &memory, nullptr))) {
    const BYTE* from = (const BYTE*)(head + 3);
    for (UINT level = 0; level < head[2]; level++) {
      const UINT row = (head[0] >> level) * 4, rows = (head[1] >> level) / 4;
      D3DLOCKED_RECT r{};
      if (SUCCEEDED(memory->LockRect(level, &r, nullptr, 0))) { for (UINT y = 0; y < rows; y++) memcpy((BYTE*)r.pBits + y * r.Pitch, from + y * row, row); memory->UnlockRect(level); }
      from += row * rows;
    }
    if (SUCCEEDED(device->CreateTexture(head[0], head[1], head[2], 0, D3DFMT_DXT5, D3DPOOL_DEFAULT, &texture, nullptr)) && FAILED(device->UpdateTexture(memory, texture))) Drop(texture);
    Drop(memory);
  }
  if (!texture) Log("the picture %s could not be made", name);
  return texture;
}

// draws "from" through a shader over the whole of "to"
static void Pass(IDirect3DPixelShader9* shader, IDirect3DTexture9* from, IDirect3DSurface9* to, float stepX, float stepY) {
  D3DSURFACE_DESC in{}, out{};
  from->GetLevelDesc(0, &in);
  to->GetDesc(&out);
  g_device->SetRenderTarget(0, to);
  const D3DVIEWPORT9 view = { 0, 0, out.Width, out.Height, 0, 1 };
  g_device->SetViewport(&view);
  g_device->SetTexture(0, from);
  g_device->SetPixelShader(shader);
  const float pixel[4] = { 1.0f / in.Width, 1.0f / in.Height, stepX, stepY };
  g_device->SetPixelShaderConstantF(0, pixel, 1);
  // Direct3D 9 counts from the corner of a pixel, textures from its middle
  const float x = 1.0f / out.Width, y = 1.0f / out.Height;
  const float quad[4][6] = { { -1 - x, 1 + y, 0, 1, 0, 0 }, { 1 - x, 1 + y, 0, 1, 1, 0 }, { -1 - x, -1 + y, 0, 1, 0, 1 }, { 1 - x, -1 + y, 0, 1, 1, 1 } };
  g_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
}

// from the next picture on the game draws its depth into a texture. The first picture has none yet
static bool HaveDepth(IDirect3DSurface9* depth, const D3DSURFACE_DESC& picture) {
  if (g_noDepth || !depth) return false;
  if (IsOurDepth(depth)) {
    if (g_manySamples) {
      // an old trick of ATI that DXVK knows as well: this value resolves the depth map in use into the texture in slot 0
      g_device->SetTexture(0, g_depth);
      Hook_SetState(g_device, D3DRS_POINTSIZE, 0x7FA05000);
      g_device->SetTexture(0, nullptr);
    }
    return true;
  }
  D3DSURFACE_DESC d{};
  depth->GetDesc(&d);
  if (g_depth || d.Width != picture.Width || d.Height != picture.Height) return false;
  const HRESULT hr = g_device->CreateTexture(d.Width, d.Height, 1, D3DUSAGE_DEPTHSTENCIL, (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z'), D3DPOOL_DEFAULT, &g_depth, nullptr);
  if (FAILED(hr)) { Log("no depth map (%08lX): no ambient occlusion and no soft sky", hr); g_noDepth = true; return false; }
  g_depth->GetSurfaceLevel(0, &g_depthSurface);
  if (d.MultiSampleType != D3DMULTISAMPLE_NONE) {
    g_manySamples = depth;
    g_manySamples->AddRef();
    Log("depth map: format %d with %d samples, copied", d.Format, d.MultiSampleType);
    return false;
  }
  g_gameDepth = depth;
  g_gameDepth->AddRef();
  Log("depth map: format %d replaced", d.Format);
  return false;
}

// Everything that the shaders change is put back at the end
struct Session {
  IDirect3DSurface9* target = nullptr, * depth = nullptr, * copy = nullptr;
  IDirect3DStateBlock9* before = nullptr;
  D3DVIEWPORT9 view{};
  bool ready = false, deep = false, began = false;

  Session(const View& eye, const Sun& sun, const Place& place) {
    if (FAILED(g_device->GetRenderTarget(0, &target)) || !target) return;
    D3DSURFACE_DESC d{};
    target->GetDesc(&d);
    if (d.Width < 320 || !MakeTextures(d) || FAILED(g_device->CreateStateBlock(D3DSBT_ALL, &before))) return;
    g_device->GetDepthStencilSurface(&depth);
    g_device->GetViewport(&view);
    g_copy->GetSurfaceLevel(0, &copy);
    deep = HaveDepth(depth, d);
    const HRESULT copied = g_device->StretchRect(target, nullptr, copy, nullptr, D3DTEXF_NONE);
    if (FAILED(copied)) { Fail("StretchRect", copied); return; }
    ready = true;
    began = SUCCEEDED(Hook_BeginScene(g_device));
    g_device->SetDepthStencilSurface(nullptr);
    const DWORD states[][2] = { { D3DRS_ZENABLE, FALSE }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_ALPHABLENDENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_STENCILENABLE, FALSE },
      { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_SCISSORTESTENABLE, FALSE }, { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_SRGBWRITEENABLE, FALSE }, { D3DRS_CLIPPLANEENABLE, 0 },
      { D3DRS_COLORWRITEENABLE, 15 } };
    for (auto& s : states) g_device->SetRenderState((D3DRENDERSTATETYPE)s[0], s[1]);
    for (int i = 0; i < 6; i++) {
      const D3DTEXTUREFILTERTYPE filter = i == 2 || i == 4 ? D3DTEXF_POINT : D3DTEXF_LINEAR;
      g_device->SetSamplerState(i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); g_device->SetSamplerState(i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
      g_device->SetSamplerState(i, D3DSAMP_MINFILTER, filter); g_device->SetSamplerState(i, D3DSAMP_MAGFILTER, filter);
      g_device->SetSamplerState(i, D3DSAMP_MIPFILTER, D3DTEXF_NONE); g_device->SetSamplerState(i, D3DSAMP_SRGBTEXTURE, FALSE);
    }
    g_device->SetVertexDeclaration(g_layout);
    g_device->SetVertexShader(g_vs);
    const float amount[8] = { g_set.shadows, g_set.clarity, g_set.sharpness, g_set.colors, g_set.glow, (float)(GetTickCount() / 16 % 64), g_set.sky, g_set.corners };
    g_device->SetPixelShaderConstantF(1, amount, 2);
    g_device->SetPixelShaderConstantF(3, &eye.nearest, 1);
    SetFrame();
    const float none[4] = {};
    g_device->SetPixelShaderConstantF(4, none, 1);
    g_device->SetPixelShaderConstantF(5, &sun.x, 3);
    g_device->SetPixelShaderConstantF(33, place.world[0], 8);
  }
  ~Session() {
    if (ready) {
      if (began) g_device->EndScene();
      for (int i = 0; i < 6; i++) g_device->SetTexture(i, nullptr);
      g_device->SetRenderTarget(0, target);
    }
    if (before) { g_device->SetDepthStencilSurface(depth); before->Apply(); g_device->SetViewport(&view); }
    Drop(before);
    Drop(copy);
    Drop(depth);
    Drop(target);
  }
  // the alpha of the game's picture stays as it is
  void Finish(int shader, IDirect3DTexture9* from) {
    g_device->SetRenderState(D3DRS_COLORWRITEENABLE, 7);
    Pass(g_ps[shader], from, target, 0, 0);
  }
};
static void PassTo(int shader, IDirect3DTexture9* from, IDirect3DTexture9* to, float stepX = 0, float stepY = 0) {
  IDirect3DSurface9* s = nullptr;
  if (FAILED(to->GetSurfaceLevel(0, &s))) return;
  Pass(g_ps[shader], from, s, stepX, stepY);
  s->Release();
}
// inside of a session: heights for new textures, a few in each picture
static void MakeHeights() {
  Watch watch("heights");
  g_picture++;
  static size_t turn = 0;
  if (g_picture % 12 == 0 && g_wanted.empty() && !g_heights.empty()) {
    // once more for one of them, and away with what has not been seen for long
    auto it = g_heights.begin();
    std::advance(it, turn++ % g_heights.size());
    if (g_picture - it->second.seen > 1800) { Drop(it->second.texture); Drop(it->second.source); g_heights.erase(it); }
    else if (it->second.texture && it->second.seen + 1 >= g_picture) { it->first->AddRef(); g_wanted.push_back(it->first); }
  }
  // few in each picture, or a new place makes the game stutter
  for (int n = 0; n < 2 && !g_wanted.empty(); n++) {
    IDirect3DTexture9* from = g_wanted.back();
    g_wanted.pop_back();
    D3DSURFACE_DESC d{};
    from->GetLevelDesc(0, &d);
    Heights& h = g_heights[from];
    const UINT w = std::clamp<UINT>(d.Width, 16, 512), t = std::clamp<UINT>(d.Height, 16, 512);
    if (h.texture && (h.width != d.Width || h.height != d.Height)) Drop(h.texture);
    // tiny ones have nothing to show
    if (d.Width < 32 || d.Height < 32 || (!h.texture && FAILED(g_device->CreateTexture(w, t, 0, D3DUSAGE_RENDERTARGET | D3DUSAGE_AUTOGENMIPMAP, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &h.texture, nullptr)))) h.useless = true;
    else {
      h.width = d.Width; h.height = d.Height; h.format = d.Format;
      for (auto s : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) g_device->SetSamplerState(0, s, D3DTADDRESS_WRAP);
      g_device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
      PassTo(HEIGHT, from, h.texture, std::max(0.0f, log2f(d.Width / 256.0f)), 0);
      h.texture->GenerateMipSubLevels();
      for (auto s : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) g_device->SetSamplerState(0, s, D3DTADDRESS_CLAMP);
      g_device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    }
    from->Release();
  }
  static size_t told = 0;
  if (g_heights.size() > told + 100) { told = g_heights.size(); Log("heights of %u textures", (unsigned)told); }
}
bool Post_ShowShade();
static bool Ready() {
  if (!g_searched) FindDevice();
  return g_device && !g_broken && (g_vs || Compile());
}

static float g_shore[4] = { -1e6f, -1e6f, 0, 0 };
static Lamps g_waterLamps{};
static float g_sunNumbers[7][4] = {};
static float g_inside[4] = {};
static void BindNoise() {
  g_device->SetTexture(9, g_noise);
  for (auto s : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) g_device->SetSamplerState(9, s, D3DTADDRESS_WRAP);
  for (auto s : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER }) g_device->SetSamplerState(9, s, D3DTEXF_LINEAR);
  g_device->SetSamplerState(9, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
}
// Before everything else: for the light of the shaders it is a part of the world
static void DrawGrass(const View& eye, const Sun& sun, const Place& place) {
  Watch watch("grass, litter, rock");
  if ((g_set.grass <= 0 && g_set.litter <= 0 && g_set.rocks <= 0) || place.rain[3] < 0.02f || Post_ShowShade() || !g_depthSurface) return;
  IDirect3DSurface9* depth = nullptr;
  g_device->GetDepthStencilSurface(&depth);
  const bool ours = IsOurDepth(depth);
  Drop(depth);
  IDirect3DStateBlock9* before = nullptr;
  const bool grass = ours && g_set.grass > 0 && Grass_Near(g_device, place), litter = ours && g_set.litter > 0 && Litter_Near(g_device, place);
  // the noise is made by the first picture
  const bool rock = ours && g_fastRelief && g_noise && g_set.rocks > 0 && Rock_Near(g_device, place);
  if ((!grass && !litter && !rock) || FAILED(g_device->CreateStateBlock(D3DSBT_ALL, &before))) return;
  const bool began = SUCCEEDED(Hook_BeginScene(g_device));
  const DWORD states[][2] = { { D3DRS_ZENABLE, TRUE }, { D3DRS_ZWRITEENABLE, TRUE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL }, { D3DRS_ALPHABLENDENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_STENCILENABLE, FALSE },
    { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_SCISSORTESTENABLE, FALSE }, { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_SRGBWRITEENABLE, FALSE }, { D3DRS_CLIPPLANEENABLE, 0 }, { D3DRS_COLORWRITEENABLE, 7 } };
  for (auto& s : states) g_device->SetRenderState((D3DRENDERSTATETYPE)s[0], s[1]);
  g_device->SetPixelShaderConstantF(3, &eye.nearest, 1);
  g_device->SetPixelShaderConstantF(5, &sun.x, 3);
  g_device->SetPixelShaderConstantF(33, place.world[0], 8);
  SetFrame();
  if (g_detail[0]) { g_device->SetTexture(5, g_detail[0]); for (auto a : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) g_device->SetSamplerState(5, a, D3DTADDRESS_WRAP); for (auto a : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER }) g_device->SetSamplerState(5, a, D3DTEXF_LINEAR); }
  Profile_Mark("rock before");
  if (rock) {
    D3DVIEWPORT9 view{};
    g_device->GetViewport(&view);
    Rock_Draw(g_device, g_moreVs[VS_ROCK], g_ps[RELIEFFAST], g_moreVs[VS_WALL], g_ps[WALL], g_noise, eye, place, std::min(g_set.rocks, 1.5f), (int)view.Height);
    Profile_Mark("rock");
    g_device->SetTexture(5, g_detail[0]);
  }
  if (litter) {
    Litter_Draw(g_device, g_moreVs[VS_LITTER], g_ps[LITTER], eye, place);
    Litter_Fall(g_device, g_moreVs[VS_FALLING]);
  }
  g_device->SetTexture(D3DVERTEXTEXTURESAMPLER0, g_noise);
  if (grass) Grass_Draw(g_device, g_moreVs[VS_GRASS], g_ps[GRASS], eye, place, std::min(g_set.grass, 1.6f) * place.rain[3]);
  if (rock && Falls_Any()) { D3DVIEWPORT9 view{}; g_device->GetViewport(&view); Falls_Draw(g_device, g_moreVs[VS_FALL], g_ps[FALL], g_noise, eye, place, (int)view.Height); }
  if (began) g_device->EndScene();
  before->Apply();
  Drop(before);
}

void Post_Early(const View& eye, const Sun& sun, const Lamps& lamps, const Place& place) {
  Watch watch("early");
  if (!Ready() || (g_set.corners <= 0 && g_set.sky <= 0 && sun.air <= 0 && g_set.lamps <= 0 && g_set.bounce <= 0 && place.weather[0] <= 0 && place.weather[1] <= 0 && place.clouds[0] <= 0 && g_set.sunShadows <= 0)) return;
  Profile_Mark("world");
  DrawGrass(eye, sun, place);
  Profile_Mark("grass");
  Session s(eye, sun, place);
  if (!s.ready || !s.deep) return;
  Profile_Mark("session");
  MakeHeights();
  Profile_Mark("heights");
  if (!g_noise && SUCCEEDED(g_device->CreateTexture(256, 256, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &g_noise, nullptr))) PassTo(NOISEMAP, g_copy, g_noise);
  BindNoise();
  // shadows of the sun. A very low one is taken a little higher, or they would be endless
  float numbers[7][4] = {};
  const float way[3] = { g_sunWay[0], std::max(g_sunWay[1], 0.13f), g_sunWay[2] }, l = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]), high[3] = { way[0] / l, way[1] / l, way[2] / l };
  const float strong = place.rain[3] * std::min(place.clouds[3], 1.0f) * (1 - 0.9f * place.clouds[1]) * std::clamp((g_sunWay[1] - 0.02f) / 0.12f, 0.0f, 1.0f) * g_set.sunShadows;
  ShadowMaps maps{};
  if (strong > 0.01f && Shadow_Draw(g_device, g_moreVs[VS_SHADOW], g_ps[SHADOW], place, high, maps)) {
    memcpy(numbers[0], maps.near_, 48);
    memcpy(numbers[3], maps.far_, 48);
    numbers[6][0] = std::min(strong, 1.3f);
    int slot = 6;
    for (auto* map : { maps.nearMap, maps.farMap, maps.people }) {
      g_device->SetTexture(slot, map);
      for (auto s : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) g_device->SetSamplerState(slot, s, D3DTADDRESS_CLAMP);
      for (auto s : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER }) g_device->SetSamplerState(slot, s, D3DTEXF_POINT);
      g_device->SetSamplerState(slot++, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    }
    g_device->SetVertexDeclaration(g_layout);
    g_device->SetVertexShader(g_vs);
  }
  g_device->SetPixelShaderConstantF(41, numbers[0], 7);
  g_device->SetTexture(2, g_depth);
  g_device->SetPixelShaderConstantF(8, lamps.light, 25);
  g_waterLamps = lamps;
  g_device->SetPixelShaderConstantF(63, g_shore, 1);
  g_inside[0] = g_set.inside * (1 - place.rain[3]);
  g_inside[1] = g_set.glowAir;
  g_device->SetPixelShaderConstantF(64, g_inside, 1);
  Profile_Mark("shadow maps");
  // the nearest three fires throw shadows
  const int fireCount = g_set.fireShadows > 0 ? (int)lamps.light[3] : 0;
  const float fires[4] = { (float)fireCount, 0, 0, fireCount ? g_set.fireShadows : 0 };
  g_device->SetPixelShaderConstantF(65, fires, 1);
  if (g_set.corners > 0 || g_set.bounce > 0 || fireCount) PassTo(HALF, g_copy, g_half);
  if (fireCount) {
    PassTo(FIRE, g_half, g_fire[0]);
    PassTo(CORNERBLUR, g_fire[0], g_fire[1], 1, 0);
    PassTo(CORNERBLUR, g_fire[1], g_fire[0], 0, 1);
    g_device->SetTexture(11, g_fire[0]);
    for (auto a : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) g_device->SetSamplerState(11, a, D3DTADDRESS_CLAMP);
    for (auto a : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER }) g_device->SetSamplerState(11, a, D3DTEXF_LINEAR);
  }
  Profile_Mark("fire shadows");
  if (g_set.corners > 0 || g_set.bounce > 0) {
  PassTo(CORNER, g_half, g_corner[0]);
  Profile_Mark("corner");
  PassTo(CORNERBLUR, g_corner[0], g_corner[1], 1, 0);
  PassTo(CORNERBLUR, g_corner[1], g_corner[0], 0, 1);
  // once more with wider steps, for the noise in the reflected light
  PassTo(CORNERBLUR, g_corner[0], g_corner[1], 2, 0);
  PassTo(CORNERBLUR, g_corner[1], g_corner[0], 0, 2);
  }
  // no shade: white
  else g_device->ColorFill(Top(g_corner[0]), nullptr, D3DCOLOR_ARGB(255, 0, 0, 0));
  Profile_Mark("corner blur");
  g_device->SetTexture(3, g_corner[0]);
  // wet ground mirrors what is around it
  if (place.weather[1] > 0) { PassTo(GROUND, g_copy, g_ground); g_device->SetTexture(4, g_ground); }
  if (place.clouds[0] > 0) { PassTo(CLOUD, g_copy, g_clouds); g_device->SetTexture(1, g_clouds); }
  Profile_Mark("clouds");
  // only the shade, for tests
  if (Post_ShowShade()) s.Finish(SHADE, g_corner[0]); else s.Finish(EARLY, g_copy);
  Profile_Mark("early");
  for (int i : { 6, 7, 8, 11 }) g_device->SetTexture(i, nullptr);
  // for the dust in the sun
  memcpy(g_sunNumbers, numbers, sizeof(numbers));
  g_sunMap = numbers[6][0] > 0 ? maps.nearMap : nullptr;
  g_sunMapFar = numbers[6][0] > 0 ? maps.farMap : nullptr;
  if (strong > 0.01f) Shadow_ClearPeople(g_device);
}

void Post_Shore(float sea, float lake) {
  g_shore[0] = sea; g_shore[1] = lake;
#if defined(__G1)
  // the magic barrier
  g_shore[2] = 1;
#endif
}
void Post_Begin() {
  if (g_is11) return;
  Profile_Start(g_device);
  g_steadyOn = g_set.steady > 0 && !g_broken && g_device && g_vs && g_depthSurface && Hook_SetTransform && g_size.Width;
  g_moving = g_steadyOn;
  if (!g_moving) { g_steadyFull = false; return; }
  g_turn = (g_turn + 1) % 64;
  const int turn = g_turn % 8 + 1;
  g_move[0] = (Halton(turn, 2) - 0.5f) * 2 / g_size.Width;
  g_move[1] = (Halton(turn, 3) - 0.5f) * 2 / g_size.Height;
  // the game sets its camera only when it has changed
  if (g_havePlain) { const D3DMATRIX m = g_plain; g_device->SetTransform(D3DTS_PROJECTION, &m); }
}
// Something else is drawn in the middle of the picture, with a camera of its own. The smoothing over time waits, and goes on afterwards
void Post_Aside(bool begin) {
  static bool moving = false, steady = false, havePlain = false, was = false;
  static D3DMATRIX plain{}, now{};
  if (!g_device || g_is11) return;
  if (begin) {
    moving = g_moving; steady = g_steadyOn; plain = g_plain; havePlain = g_havePlain;
    was = SUCCEEDED(g_device->GetTransform(D3DTS_PROJECTION, &now));
    g_moving = g_steadyOn = false;
    return;
  }
  g_moving = moving; g_steadyOn = steady; g_plain = plain; g_havePlain = havePlain;
  if (was && Hook_SetTransform) Hook_SetTransform(g_device, D3DTS_PROJECTION, &now);
}
void Post_End() {
  if (!g_moving && !g_steadyOn) return;
  g_moving = false;
  g_steadyOn = false;
  if (g_havePlain) { const D3DMATRIX m = g_plain; Hook_SetTransform(g_device, D3DTS_PROJECTION, &m); }
}

bool Post_HasClouds() { return g_set.shader && g_set.clouds > 0 && !g_is11 && !g_broken && g_depthSurface && g_vs; }

// ================================================================ water
bool Post_WaterBegin(const View& eye) {
  if (g_set.water <= 0 || Post_ShowShade() || g_is11 || !Ready() || !g_depthSurface || !g_ground) return false;
  IDirect3DSurface9* depth = nullptr;
  g_device->GetDepthStencilSurface(&depth);
  const bool ours = IsOurDepth(depth);
  Drop(depth);
  if (!ours) return false;
  {
    // the picture and the distances without water
    Session s(eye, Sun{}, Place{});
    if (!s.ready || !s.deep) return false;
    IDirect3DSurface9* to = nullptr;
    g_bottom->GetSurfaceLevel(0, &to);
    g_device->StretchRect(s.copy, nullptr, to, nullptr, D3DTEXF_NONE);
    Drop(to);
    g_device->SetTexture(2, g_depth);
    PassTo(GROUND, g_copy, g_ground);
  }
  Profile_Mark("water copy");
  g_device->GetRenderState(D3DRS_ZWRITEENABLE, &g_wantedWrite);
  g_leaveDepth = true;
  Hook_SetState(g_device, D3DRS_ZWRITEENABLE, TRUE);
  return true;
}
void Post_WaterEnd(const View& eye, const Sun& sun, const Place& place) {
  Profile_Mark("water polygons");
  g_leaveDepth = false;
  Hook_SetState(g_device, D3DRS_ZWRITEENABLE, g_wantedWrite);
  Session s(eye, sun, place);
  if (!s.ready || !s.deep) return;
  g_device->SetTexture(2, g_depth);
  g_device->SetTexture(4, g_ground);
  g_device->SetTexture(5, g_bottom);
  g_device->SetPixelShaderConstantF(8, g_waterLamps.light, 25);
  // who wades through it
  float feet[8][4] = {}, speed[8] = {};
  const float at[3] = { place.world[0][3], place.world[1][3], place.world[2][3] };
  Scene_Feet(at, feet, speed);
  for (int i = 0; i < 8; i++) feet[i][3] = feet[i][3] > 0 ? 0.12f + 0.88f * speed[i] : 0;
  g_device->SetPixelShaderConstantF(76, feet[0], 8);
  BindNoise();
  s.Finish(WATER, g_copy);
  Profile_Mark("water");
}

void Post_Late(const View& eye, const Sun& sun, const Place& place) {
  Watch watch("late");
  const bool ready = Ready();
  if (g_is11) { Post11_Late(); return; }
  if (!ready) return;
  if (Post_ShowShade()) return;
  Sun seen = sun;
  if (!g_depthSurface) seen.rays = 0;
  Profile_Mark("smoke etc.");
  Session s(eye, seen, place);
  if (!s.ready) return;
  if (!s.deep && (seen.rays > 0 || place.weather[2] > 0)) return;
  if (s.deep) g_device->SetTexture(2, g_depth);
  Profile_Mark("late session");
  IDirect3DTexture9* picture = g_copy;
  g_moving = false;
  if (g_steadyOn && s.deep) {
    float numbers[4][4];
    memcpy(numbers[0], g_earlier, 48);
    // a jump of the camera is a new view
    float far_ = 0, turned = 0;
    for (int i = 0; i < 3; i++) { far_ += (place.world[i][3] - g_earlier[i][3]) * (place.world[i][3] - g_earlier[i][3]); turned += place.world[i][2] * g_earlier[i][2]; }
    const bool go = g_steadyFull && far_ < 150.0f * 150.0f && turned > 0.90f;
    numbers[3][0] = g_move[0] * 0.5f;
    numbers[3][1] = -g_move[1] * 0.5f;
    numbers[3][2] = go ? 0.90f * std::min(g_set.steady, 1.07f) : 0;
    numbers[3][3] = 0;
    g_device->SetPixelShaderConstantF(67, numbers[0], 4);
    g_device->SetTexture(1, g_steady[g_steadyNow]);
    g_steadyNow ^= 1;
    PassTo(STEADY, g_copy, g_steady[g_steadyNow]);
    picture = g_steady[g_steadyNow];
    g_steadyFull = true;
    memcpy(g_earlier, place.world, 48);
  }
  else {
    g_steadyFull = false;
    if (g_set.edges > 0) { PassTo(EDGES, g_copy, g_smooth); picture = g_smooth; }
  }
  Profile_Mark("edges");
  PassTo(SMALL, picture, g_small[0]);
  for (float step : { 1.0f, 2.0f, 3.0f }) {
    PassTo(BLUR, g_small[0], g_small[1], step, 0);
    PassTo(BLUR, g_small[1], g_small[0], 0, step);
  }
  if (seen.rays > 0) {
    PassTo(RAYSTART, picture, g_corner[0]);
    PassTo(RAY, g_corner[0], g_corner[1], 0.85f, 1);
    PassTo(RAY, g_corner[1], g_corner[0], 0.12f, 1);
    g_device->SetTexture(3, g_corner[0]);
  }
  Profile_Mark("glow, rays");
  // how bright it is: a second until the eye has got used to it
  if (g_set.daylight > 0 && s.deep) {
    const ULONGLONG time = GetTickCount64();
    const float passed = std::min((time - g_meterTime) / 1000.0f, 5.0f);
    g_meterTime = time;
    g_device->SetTexture(12, g_meter[g_meterNow]);
    for (auto a : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER }) g_device->SetSamplerState(12, a, D3DTEXF_POINT);
    g_meterNow ^= 1;
    PassTo(METER, g_small[0], g_meter[g_meterNow], 1 - expf(-passed * 1.6f), 0);
    g_device->SetTexture(12, g_meter[g_meterNow]);
  }
  g_inside[3] = s.deep ? g_set.daylight : 0;
  // the air around lamps. Without a texture there it would be black, which means nothing
  g_inside[2] = 0;
  const bool beams = g_sunMap && g_sunMapFar && g_set.beams > 0;
  if (s.deep && (((g_inside[1] > 0 || g_set.haze > 0) && g_waterLamps.light[2] > 0) || beams) && g_noise) {
    g_inside[2] = g_set.haze;
    // the air glows around the flame, not around the light of the game
    const Lamps flames = g_waterLamps.AtSource(false);
    g_device->SetPixelShaderConstantF(8, flames.light, 25);
    g_device->SetPixelShaderConstantF(64, g_inside, 1);
    BindNoise();
    float sunNumbers[7][4];
    memcpy(sunNumbers, g_sunNumbers, sizeof(sunNumbers));
    sunNumbers[6][1] = beams ? g_set.beams : 0;
    if (!beams) sunNumbers[6][0] = 0;
    g_device->SetPixelShaderConstantF(41, sunNumbers[0], 7);
    g_device->SetTexture(6, g_sunMap);
    g_device->SetTexture(7, g_sunMapFar);
    for (int slot : { 6, 7 }) {
      for (auto a : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) g_device->SetSamplerState(slot, a, D3DTADDRESS_CLAMP);
      for (auto a : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER }) g_device->SetSamplerState(slot, a, D3DTEXF_POINT);
    }
    PassTo(AIR, picture, g_air);
    if (beams) {
      // the steps begin at another place in each pixel. Smoothed, but not across edges
      PassTo(CORNERBLUR, g_air, g_half, 1, 0);
      PassTo(CORNERBLUR, g_half, g_air, 0, 1);
    }
    g_device->SetTexture(7, nullptr);
    g_device->SetTexture(10, g_air);
    for (auto a : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) g_device->SetSamplerState(10, a, D3DTADDRESS_CLAMP);
    for (auto a : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER }) g_device->SetSamplerState(10, a, D3DTEXF_LINEAR);
  }
  else g_device->SetTexture(10, nullptr);
  Profile_Mark("air");
  g_device->SetTexture(1, g_small[0]);
  g_device->SetPixelShaderConstantF(64, g_inside, 1);
  s.Finish(FINAL, picture);
  g_device->SetTexture(10, nullptr);
  g_device->SetTexture(12, nullptr);
  Profile_Mark("final");
  if (s.deep) {
    const float night = std::min(1 - std::clamp((std::max({ place.above[0], place.above[1], place.above[2] }) - 0.14f) / 0.20f, 0.0f, 1.0f), sun.night);
    const float strength[3] = { g_set.sparks, g_set.dust, g_set.fireflies * night * place.rain[3] * (1 - place.clouds[1]) };
    g_device->SetPixelShaderConstantF(41, g_sunNumbers[0], 7);
    g_device->SetTexture(6, g_sunMap);
    for (auto a : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER }) g_device->SetSamplerState(6, a, D3DTEXF_POINT);
    D3DSURFACE_DESC d{};
    s.target->GetDesc(&d);
    Sparks_Draw(g_device, g_moreVs[VS_SPARK], g_ps[SPARK], eye, place, g_waterLamps, strength, d.Height);
    g_device->SetTexture(6, nullptr);
  }
  Profile_Mark("sparks");
}

void Post_Rain(bool on) {
  if (!g_device || !Hook_SetState || on == g_rainNow) return;
  if (on) {
    g_device->GetRenderState(D3DRS_ZWRITEENABLE, &g_rainWrite);
    static bool told = false;
    if (!told) { told = true; Log("rain: writes depth %lu", g_rainWrite); }
    Hook_SetState(g_device, D3DRS_ZWRITEENABLE, FALSE);
    g_rainNow = true;
  } else {
    g_rainNow = false;
    Hook_SetState(g_device, D3DRS_ZWRITEENABLE, g_rainWrite);
  }
}

bool Post_ShowShade() { static const bool show = GetEnvironmentVariableA("ZVISUALS_SHADE", nullptr, 0) > 0; return show; }
void Post_Save(const char* path, bool quarter) {
  if (!g_searched) FindDevice();
  if (!g_device) return;
  IDirect3DSurface9* target = nullptr, * plain = nullptr;
  if (FAILED(g_device->GetRenderTarget(0, &target)) || !target) return;
  D3DSURFACE_DESC d{};
  target->GetDesc(&d);
  // with MSAA there are several samples for each pixel, so first a plain copy
  IDirect3DSurface9* flat = nullptr;
  if (d.MultiSampleType != D3DMULTISAMPLE_NONE && SUCCEEDED(g_device->CreateRenderTarget(d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &flat, nullptr))) {
    g_device->StretchRect(target, nullptr, flat, nullptr, D3DTEXF_NONE);
    Drop(target);
    target = flat;
  }
  // a quarter of the size, for films of single pictures
  IDirect3DSurface9* less = nullptr;
  if (quarter && SUCCEEDED(g_device->CreateRenderTarget(d.Width / 4, d.Height / 4, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &less, nullptr))) {
    g_device->StretchRect(target, nullptr, less, nullptr, D3DTEXF_LINEAR);
    Drop(target);
    target = less;
    d.Width /= 4;
    d.Height /= 4;
  }
  D3DLOCKED_RECT r{};
  if (SUCCEEDED(g_device->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &plain, nullptr)) && SUCCEEDED(g_device->GetRenderTargetData(target, plain)) && SUCCEEDED(plain->LockRect(&r, nullptr, D3DLOCK_READONLY))) {
    BITMAPFILEHEADER f{ 0x4D42, 54 + d.Width * d.Height * 4, 0, 0, 54 };
    BITMAPINFOHEADER b{ 40, (LONG)d.Width, -(LONG)d.Height, 1, 32 };
    std::ofstream out(path, std::ios::binary);
    out.write((const char*)&f, sizeof(f));
    out.write((const char*)&b, sizeof(b));
    for (UINT y = 0; y < d.Height; y++) out.write((const char*)r.pBits + y * r.Pitch, d.Width * 4);
    plain->UnlockRect();
  }
  Drop(plain);
  Drop(target);
}

} // namespace ENGINE
