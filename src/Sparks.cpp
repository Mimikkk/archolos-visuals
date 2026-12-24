// Sparks over fires, dust in the light, fireflies, glitter around magic. All of them are little cards that know nothing but a few random
// numbers. Where they are, how bright and in which color is worked out on the graphics card for each picture (VS_Spark), so the processor
// only says "draw" four times.

#include <Windows.h>
#include <vector>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include "Shadow.h"
#include "Scene.h"

namespace Gothic_II_Addon {

template <class T> static void Drop(T*& p) { if (p) { p->Release(); p = nullptr; } }
// The name must not be used in another file: the linker keeps only one std::vector for each name, whatever the size
struct CardCorner { float x, y, seed[4], root[3]; };
static const float kSides[6][2] = { { -1, -1 }, { -1, 1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { 1, -1 } };
// the fireflies of one square of the world. They stay where they are, so it is made once
struct Swarm { IDirect3DVertexBuffer9* buffer = nullptr; UINT count = 0; bool ready = false; };
static std::unordered_map<unsigned, Swarm> g_swarms;
static unsigned g_world = 0;
static const int kCards = 1600;
static IDirect3DVertexBuffer9* g_cards = nullptr;
static IDirect3DVertexDeclaration9* g_layout = nullptr;

static void DropSwarms() { for (auto& s : g_swarms) Drop(s.second.buffer); g_swarms.clear(); }
void Sparks_Drop() { DropSwarms(); Drop(g_cards); Drop(g_layout); }

static IDirect3DVertexBuffer9* Upload(IDirect3DDevice9* device, const std::vector<CardCorner>& all) {
  const UINT bytes = (UINT)(all.size() * sizeof(CardCorner));
  IDirect3DVertexBuffer9* buffer = nullptr;
  void* to = nullptr;
  if (!bytes || FAILED(device->CreateVertexBuffer(bytes, D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &buffer, nullptr))) return nullptr;
  if (FAILED(buffer->Lock(0, bytes, &to, 0))) { Drop(buffer); return nullptr; }
  memcpy(to, all.data(), bytes);
  buffer->Unlock();
  return buffer;
}

static void Swarms(IDirect3DDevice9* device, const Place& place) {
  const unsigned world = Scene_World();
  if (world != g_world) { DropSwarms(); g_world = world; }
  if (!world) return;
  const int cx = (int)floorf(place.world[0][3] / kCell), cz = (int)floorf(place.world[2][3] / kCell);
  for (auto it = g_swarms.begin(); it != g_swarms.end();) {
    const int x = (int)(it->first >> 16) - 32768, z = (int)(it->first & 0xFFFF) - 32768;
    if (std::max(abs(x - cx), abs(z - cz)) > 2) { Drop(it->second.buffer); it = g_swarms.erase(it); } else ++it;
  }
  for (int x = cx - 1; x <= cx + 1; x++) for (int z = cz - 1; z <= cz + 1; z++) {
    Swarm& s = g_swarms[(unsigned)(x + 32768) << 16 | ((unsigned)(z + 32768) & 0xFFFF)];
    if (s.ready) continue;
    s.ready = true;
    std::vector<ForestSpot> spots;
    Scene_Forest(x, z, spots);
    std::vector<CardCorner> all;
    unsigned n = (unsigned)(x * 31 + z * 1009) | 1;
    auto chance = [&] { n = n * 1664525u + 1013904223u; return (n >> 8) / 16777216.0f; };
    for (const ForestSpot& p : spots) {
      const float a = chance(), b = chance(), c = chance(), d = chance();
      for (auto& k : kSides) all.push_back({ k[0], k[1], { a, b, c, d }, { p.x, p.y, p.z } });
    }
    s.buffer = Upload(device, all);
    s.count = s.buffer ? (UINT)spots.size() : 0;
    // one square in each picture
    return;
  }
}

static bool Make(IDirect3DDevice9* device) {
  if (g_cards) return true;
  const D3DVERTEXELEMENT9 layout[] = { { 0, 0, D3DDECLTYPE_FLOAT2, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 8, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_TEXCOORD, 0 }, { 0, 24, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_TEXCOORD, 1 }, D3DDECL_END() };
  if (!g_layout && FAILED(device->CreateVertexDeclaration(layout, &g_layout))) return false;
  std::vector<CardCorner> all;
  unsigned n = 12345;
  auto chance = [&] { n = n * 1664525u + 1013904223u; return (n >> 8) / 16777216.0f; };
  for (int i = 0; i < kCards; i++) {
    const float a = chance(), b = chance(), c = chance(), d = chance();
    for (auto& k : kSides) all.push_back({ k[0], k[1], { a, b, c, d }, {} });
  }
  g_cards = Upload(device, all);
  return g_cards != nullptr;
}

// strength: sparks and glitter, dust, fireflies
void Sparks_Draw(IDirect3DDevice9* device, IDirect3DVertexShader9* vs, IDirect3DPixelShader9* ps, const View& eye, const Place& place, const Lamps& lamps, const float strength[3], int height) {
  if (!Make(device)) return;
  if (strength[2] > 0.01f) Swarms(device, place);
  device->SetVertexDeclaration(g_layout);
  device->SetVertexShader(vs);
  device->SetPixelShader(ps);
  device->SetStreamSource(0, g_cards, 0, sizeof(CardCorner));
  device->SetVertexShaderConstantF(3, &eye.nearest, 1);
  device->SetVertexShaderConstantF(33, place.world[0], 8);
  device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
  device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
  device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
  device->SetRenderState(D3DRS_COLORWRITEENABLE, 7);
  // 0 = sparks and glitter, 1 = dust, 2 = the light of the fireflies on what is around them, 3 = fireflies
  const float much[4] = { strength[0], strength[1], strength[2], strength[2] };
  const int count[2] = { 900, kCards };
  for (int kind = 0; kind < 4; kind++) {
    if (much[kind] <= 0.01f || (kind == 0 && lamps.light[2] < 1)) continue;
    const Lamps mine = lamps.AtSource(kind == 0);
    device->SetVertexShaderConstantF(8, mine.light, 25);
    const float set[4] = { (float)kind, much[kind], 2.0f / height, 0 };
    device->SetVertexShaderConstantF(49, set, 1);
    device->SetPixelShaderConstantF(66, set, 1);
    // light multiplies what is there, everything else is added
    device->SetRenderState(D3DRS_SRCBLEND, kind == 2 ? D3DBLEND_DESTCOLOR : D3DBLEND_ONE);
    if (kind < 2) { device->DrawPrimitive(D3DPT_TRIANGLELIST, 0, count[kind] * 2); continue; }
    for (auto& s : g_swarms) {
      if (!s.second.buffer) continue;
      device->SetStreamSource(0, s.second.buffer, 0, sizeof(CardCorner));
      device->DrawPrimitive(D3DPT_TRIANGLELIST, 0, s.second.count * 2);
    }
  }
  device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
}

} // namespace Gothic_II_Addon
