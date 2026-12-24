// Grass. Tufts stand wherever the ground has a picture of grass or of a forest floor. They have no color of their own: they take it from the
// ground below them, as it is on the screen, with its light and its shadow. So they fit at any time of the day.

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include "Scene.h"
#include "Shadow.h"

namespace Gothic_II_Addon {

template <class T> static void Drop(T*& p) { if (p) { p->Release(); p = nullptr; } }

// root, then: side and height of the corner, a number that is different for each tuft, direction
struct GrassCorner { float x, y, z, side, up, chance, turn; };
struct Field { IDirect3DVertexBuffer9* buffer = nullptr; UINT triangles = 0; bool ready = false; };
static std::unordered_map<unsigned, Field> g_fields;
static IDirect3DVertexDeclaration9* g_layout = nullptr;
static unsigned g_world = 0;
static const float kReach = 2600;

void Grass_Drop() {
  for (auto& f : g_fields) Drop(f.second.buffer);
  g_fields.clear();
  Drop(g_layout);
}

// the same numbers for the same place every time
static unsigned g_seed = 1;
static float Chance() { g_seed = g_seed * 1664525u + 1013904223u; return (g_seed >> 8) / 16777216.0f; }

static void Plant(IDirect3DDevice9* device, Field& field, int cx, int cz) {
  field.ready = true;
  static std::vector<GrassGround> ground;
  Scene_Grass(cx, cz, ground);
  static std::vector<GrassCorner> corners;
  corners.clear();
  g_seed = (unsigned)(cx * 7919 + cz * 104729) | 1;
  float rest = 0;
  for (const GrassGround& g : ground) {
    const float a[3] = { g.p[1][0] - g.p[0][0], g.p[1][1] - g.p[0][1], g.p[1][2] - g.p[0][2] }, b[3] = { g.p[2][0] - g.p[0][0], g.p[2][1] - g.p[0][1], g.p[2][2] - g.p[0][2] };
    const float n[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
    // one tuft for so many square cm
    const float wanted = 0.5f * sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) / 1500 * g.dense + rest;
    const int count = (int)wanted;
    rest = wanted - count;
    for (int i = 0; i < count && corners.size() < 360000; i++) {
      float s = Chance(), t = Chance();
      if (s + t > 1) { s = 1 - s; t = 1 - t; }
      const float at[3] = { g.p[0][0] + a[0] * s + b[0] * t, g.p[0][1] + a[1] * s + b[1] * t, g.p[0][2] + a[2] * s + b[2] * t };
      const float chance = Chance(), turn = Chance() * 6.2831853f;
      static const float kCorners[6][2] = { { -1, 0 }, { -1, 1 }, { 1, 1 }, { -1, 0 }, { 1, 1 }, { 1, 0 } };
      for (auto& k : kCorners) corners.push_back({ at[0], at[1], at[2], k[0], k[1], chance, turn });
    }
  }
  field.triangles = (UINT)corners.size() / 3;
  if (!field.triangles) return;
  const UINT bytes = (UINT)(corners.size() * sizeof(GrassCorner));
  void* to = nullptr;
  if (FAILED(device->CreateVertexBuffer(bytes, D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &field.buffer, nullptr)) || FAILED(field.buffer->Lock(0, bytes, &to, 0))) { Drop(field.buffer); field.triangles = 0; return; }
  memcpy(to, corners.data(), bytes);
  field.buffer->Unlock();
}

bool Grass_Near(IDirect3DDevice9* device, const Place& place) {
  const unsigned world = Scene_World();
  if (!world) return false;
  if (world != g_world) { Grass_Drop(); g_world = world; }
  const int cx = (int)floorf(place.world[0][3] / kCell), cz = (int)floorf(place.world[2][3] / kCell);
  // away with what is far behind
  for (auto it = g_fields.begin(); it != g_fields.end();) {
    const int x = (int)(it->first >> 16) - 32768, z = (int)(it->first & 0xFFFF) - 32768;
    if (std::max(abs(x - cx), abs(z - cz)) > 2) { Drop(it->second.buffer); it = g_fields.erase(it); } else ++it;
  }
  bool any = false, made = false;
  for (int x = cx - 1; x <= cx + 1; x++) for (int z = cz - 1; z <= cz + 1; z++) {
    Field& f = g_fields[(unsigned)(x + 32768) << 16 | (unsigned)(z + 32768) & 0xFFFF];
    // one new field in each picture
    if (!f.ready && !made) { Plant(device, f, x, z); made = f.triangles > 0; }
    any |= f.buffer != nullptr;
  }
  return any;
}

void Grass_Draw(IDirect3DDevice9* device, IDirect3DVertexShader9* vs, IDirect3DPixelShader9* ps, const View& eye, const Place& place, float strength) {
  if (!g_layout) {
    const D3DVERTEXELEMENT9 layout[] = { { 0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 12, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
    if (FAILED(device->CreateVertexDeclaration(layout, &g_layout))) return;
  }
  device->SetVertexDeclaration(g_layout);
  device->SetVertexShader(vs);
  device->SetPixelShader(ps);
  device->SetVertexShaderConstantF(3, &eye.nearest, 1);
  device->SetVertexShaderConstantF(33, place.world[0], 8);
  const float set[4] = { kReach, strength, 0, 0 };
  device->SetVertexShaderConstantF(48, set, 1);
  for (auto& f : g_fields) {
    if (!f.second.buffer) continue;
    device->SetStreamSource(0, f.second.buffer, 0, sizeof(GrassCorner));
    device->DrawPrimitive(D3DPT_TRIANGLELIST, 0, f.second.triangles);
  }
}

} // namespace Gothic_II_Addon
