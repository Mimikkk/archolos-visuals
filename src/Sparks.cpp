// Sparks over fires, dust in the light, fireflies, glitter around magic. All of them are little cards that know nothing but a few random
// numbers. Where they are, how bright and in which color is worked out on the graphics card for each picture (VS_Spark), so the processor
// only says "draw" four times.

#include <Windows.h>
#include <vector>
#include "Shadow.h"

namespace Gothic_II_Addon {

template <class T> static void Drop(T*& p) { if (p) { p->Release(); p = nullptr; } }
// The name must not be used in another file: the linker keeps only one std::vector for each name, whatever the size
struct CardCorner { float x, y, seed[4]; };
static const int kCards = 1600;
static IDirect3DVertexBuffer9* g_cards = nullptr;
static IDirect3DVertexDeclaration9* g_layout = nullptr;

void Sparks_Drop() { Drop(g_cards); Drop(g_layout); }

static bool Make(IDirect3DDevice9* device) {
  if (g_cards) return true;
  const D3DVERTEXELEMENT9 layout[] = { { 0, 0, D3DDECLTYPE_FLOAT2, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 8, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
  if (!g_layout && FAILED(device->CreateVertexDeclaration(layout, &g_layout))) return false;
  std::vector<CardCorner> all;
  unsigned n = 12345;
  auto chance = [&] { n = n * 1664525u + 1013904223u; return (n >> 8) / 16777216.0f; };
  for (int i = 0; i < kCards; i++) {
    const float a = chance(), b = chance(), c = chance(), d = chance();
    static const float kCorners[6][2] = { { -1, -1 }, { -1, 1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { 1, -1 } };
    for (auto& k : kCorners) all.push_back({ k[0], k[1], { a, b, c, d } });
  }
  const UINT bytes = (UINT)(all.size() * sizeof(CardCorner));
  void* to = nullptr;
  if (FAILED(device->CreateVertexBuffer(bytes, D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &g_cards, nullptr)) || FAILED(g_cards->Lock(0, bytes, &to, 0))) { Drop(g_cards); return false; }
  memcpy(to, all.data(), bytes);
  g_cards->Unlock();
  return true;
}

// strength: sparks and glitter, dust, fireflies
void Sparks_Draw(IDirect3DDevice9* device, IDirect3DVertexShader9* vs, IDirect3DPixelShader9* ps, const View& eye, const Place& place, const Lamps& lamps, const float strength[3], int height) {
  if (!Make(device)) return;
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
  const int count[4] = { 900, 1600, 90, 90 };
  for (int kind = 0; kind < 4; kind++) {
    if (much[kind] <= 0.01f || (kind == 0 && lamps.light[2] < 1)) continue;
    const Lamps mine = lamps.AtSource(kind == 0);
    device->SetVertexShaderConstantF(8, mine.light, 25);
    const float set[4] = { (float)kind, much[kind], 2.0f / height, 0 };
    device->SetVertexShaderConstantF(49, set, 1);
    device->SetPixelShaderConstantF(66, set, 1);
    // light multiplies what is there, everything else is added
    device->SetRenderState(D3DRS_SRCBLEND, kind == 2 ? D3DBLEND_DESTCOLOR : D3DBLEND_ONE);
    device->DrawPrimitive(D3DPT_TRIANGLELIST, 0, count[kind] * 2);
  }
  device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
}

} // namespace Gothic_II_Addon
