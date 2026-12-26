// What lies on the ground: stones on paths, gravel, beaches and rock, fallen leaves in forests. Like the grass they stand where the picture of
// the ground says so, always at the same places, and are drawn before the light of the shaders. No picture is needed: a stone is a ball
// with twenty sides that has been pushed out of shape, a leaf is a card that the shader cuts out.

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include "Scene.h"
#include "Shadow.h"

namespace ENGINE {

template <class T> static void Drop(T*& p) { if (p) { p->Release(); p = nullptr; } }

// turned: direction of the surface. what: red and green = place on a leaf, blue = 1 for a leaf, alpha = a number of its own.
// tone: color, alpha: how much light there is
struct LitterPoint { float x, y, z; DWORD turned, what, tone; };
struct Heap { float forest = 0; IDirect3DVertexBuffer9* points = nullptr; IDirect3DIndexBuffer9* corners = nullptr; UINT count = 0, triangles = 0; bool ready = false; };
static std::unordered_map<unsigned, Heap> g_heaps;
static IDirect3DVertexDeclaration9* g_litterLayout = nullptr;
// leaves that fall. How much forest there is around the camera, 0 to 1
static IDirect3DVertexBuffer9* g_falling = nullptr;
static const UINT kFalling = 90;
static float g_forest = 0;
static unsigned g_litterWorld = 0;
static const float kLitterReach = 2300;

static void Clear(Heap& h) { Drop(h.points); Drop(h.corners); }
void Litter_Drop() {
  for (auto& h : g_heaps) Clear(h.second);
  g_heaps.clear();
  Drop(g_litterLayout);
  Drop(g_falling);
}

static unsigned g_litterSeed = 1;
static float Any() { g_litterSeed = g_litterSeed * 1664525u + 1013904223u; return (g_litterSeed >> 8) / 16777216.0f; }
static DWORD Pack(float x, float y, float z, float w) { return D3DCOLOR_COLORVALUE(std::clamp(x, 0.0f, 1.0f), std::clamp(y, 0.0f, 1.0f), std::clamp(z, 0.0f, 1.0f), std::clamp(w, 0.0f, 1.0f)); }

// twelve corners and twenty sides of an icosahedron
static const float kA = 0.5257311f, kB = 0.8506508f;
static const float kBall[12][3] = { { -kA, 0, kB }, { kA, 0, kB }, { -kA, 0, -kB }, { kA, 0, -kB }, { 0, kB, kA }, { 0, kB, -kA }, { 0, -kB, kA }, { 0, -kB, -kA }, { kB, kA, 0 }, { -kB, kA, 0 }, { kB, -kA, 0 }, { -kB, -kA, 0 } };
static const BYTE kSides[60] = { 0, 4, 1, 0, 9, 4, 9, 5, 4, 4, 5, 8, 4, 8, 1, 8, 10, 1, 8, 3, 10, 5, 3, 8, 5, 2, 3, 2, 7, 3, 7, 10, 3, 7, 6, 10, 7, 11, 6, 11, 0, 6, 0, 1, 6, 6, 1, 10, 9, 0, 11, 9, 11, 2, 9, 2, 5, 7, 2, 11 };

void Litter_Again(unsigned key) { const auto it = g_heaps.find(key); if (it != g_heaps.end()) it->second.ready = false; }
static void Strew(IDirect3DDevice9* device, Heap& heap, int cx, int cz) {
  Watch watch("litter");
  heap.ready = true;
  Clear(heap);
  heap.count = heap.triangles = 0;
  static std::vector<LitterGround> ground;
  Scene_Litter(cx, cz, ground);
  static std::vector<LitterPoint> points;
  static std::vector<WORD> corners;
  points.clear();
  corners.clear();
  g_litterSeed = (unsigned)(cx * 15731 + cz * 789221) | 1;
  float stones = 0, leaves = 0, floor_ = 0;
  for (const LitterGround& g : ground) {
    const float a[3] = { g.p[1][0] - g.p[0][0], g.p[1][1] - g.p[0][1], g.p[1][2] - g.p[0][2] }, b[3] = { g.p[2][0] - g.p[0][0], g.p[2][1] - g.p[0][1], g.p[2][2] - g.p[0][2] };
    float n[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
    const float twice = std::max(sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), 0.001f), area = twice / 20000;
    const float up = n[1] < 0 ? -1.0f : 1.0f;
    for (float& c : n) c *= up / twice;
    // so many for each square meter
    stones += area * 8.5f * g.stones;
    leaves += area * 13.0f * g.leaves;
    floor_ += area * g.leaves;
    const int all = (int)stones + (int)leaves, firstLeaf = (int)stones;
    stones -= (int)stones;
    leaves -= (int)leaves;
    for (int i = 0; i < all && points.size() < 65000; i++) {
      float s = Any(), t = Any();
      if (s + t > 1) { s = 1 - s; t = 1 - t; }
      const float at[3] = { g.p[0][0] + a[0] * s + b[0] * t, g.p[0][1] + a[1] * s + b[1] * t, g.p[0][2] + a[2] * s + b[2] * t };
      const float own = Any(), turn = Any() * 6.2831853f, c = cosf(turn), k = sinf(turn), light = g.light[0] + (g.light[1] - g.light[0]) * s + (g.light[2] - g.light[0]) * t;
      const WORD first = (WORD)points.size();
      if (i < firstLeaf) {
        // heaps and empty places: many stones lie together
        if (sinf(at[0] / 170 + 2 * sinf(at[2] / 230)) * sinf(at[2] / 150 + 1.3f) < Any() * 1.4f - 0.9f) continue;
        const float kind = Any(), size = kind < 0.70f ? 2.0f + 3.2f * Any() : kind < 0.965f ? 5.0f + 6.5f * Any() : 9.0f + 7.0f * Any() * std::min(g.stones + 0.3f, 1.0f);
        const float flat = 0.50f + 0.35f * Any(), long_ = 0.75f + 0.55f * Any();
        // between the color of the ground and grey
        const float grey = (g.color[0] * 0.3f + g.color[1] * 0.59f + g.color[2] * 0.11f) * (0.85f + 0.35f * Any()), much = 0.25f + 0.30f * Any();
        const DWORD tone = Pack(g.color[0] + (grey * 1.03f - g.color[0]) * much, g.color[1] + (grey - g.color[1]) * much, g.color[2] + (grey * 0.96f - g.color[2]) * much, light);
        for (const auto& v : kBall) {
          const float r = size * (0.70f + 0.52f * Any()), x = v[0] * r * long_, y = v[1] * r * flat, z = v[2] * r, rx = x * c - z * k, rz = x * k + z * c, nx = v[0] * c - v[2] * k, nz = v[0] * k + v[2] * c;
          // on a slope it lies as the slope does, and a third of it is in the ground
          points.push_back({ at[0] + rx + n[0] * y, at[1] + y * n[1] + size * flat * 0.30f - (rx * n[0] + rz * n[2]) / std::max(n[1], 0.5f), at[2] + rz + n[2] * y, Pack(nx * 0.5f + 0.5f, v[1] / flat * 0.35f + 0.5f, nz * 0.5f + 0.5f, 0.35f + v[1] * 0.65f), Pack(0, 0, 0, own), tone });
        }
        for (BYTE side : kSides) corners.push_back(first + side);
      }
      else {
        const float size = 3.6f + 3.4f * Any(), lift = 0.5f + 0.9f * Any(), tilt = (Any() - 0.5f) * 0.9f;
        static const float kKinds[5][3] = { { 0.42f, 0.27f, 0.12f }, { 0.52f, 0.37f, 0.13f }, { 0.33f, 0.20f, 0.11f }, { 0.46f, 0.21f, 0.10f }, { 0.36f, 0.36f, 0.14f } };
        const float* color = kKinds[(int)(Any() * 4.999f)];
        const float bright = 0.75f + 0.5f * Any();
        const DWORD tone = Pack(color[0] * bright, color[1] * bright, color[2] * bright, light);
        static const float kEdge[4][2] = { { -1, -1 }, { -1, 1 }, { 1, 1 }, { 1, -1 } };
        for (const auto& e : kEdge) {
          const float x = e[0] * size * 0.62f, z = e[1] * size, rx = x * c - z * k, rz = x * k + z * c;
          points.push_back({ at[0] + rx, at[1] + lift + x * tilt - (rx * n[0] + rz * n[2]) / std::max(n[1], 0.5f), at[2] + rz, Pack(n[0] * 0.5f + 0.5f - tilt * c * 0.3f, n[1] * 0.5f + 0.5f, n[2] * 0.5f + 0.5f - tilt * k * 0.3f, 0), Pack(e[0] * 0.5f + 0.5f, e[1] * 0.5f + 0.5f, 1, own), tone });
        }
        for (int q : { 0, 1, 2, 0, 2, 3 }) corners.push_back((WORD)(first + q));
      }
    }
  }
  // rubble at the foot of rocks: small pieces everywhere, large ones now and then
  if (const auto* feet = Rock_Feet((unsigned)(cx + 32768) << 16 | (unsigned)(cz + 32768) & 0xFFFF)) for (const RockFoot& r : *feet) {
    if (r.top) continue;
    const int many = (int)(Any() * 3.2f);
    for (int i = 0; i < many && points.size() < 65000; i++) {
      const float kind = Any(), size = kind < 0.72f ? 2.5f + 5 * Any() : kind < 0.95f ? 8 + 9 * Any() : 17 + 15 * Any(), out = 14 + 70 * Any() * Any(), along = (Any() - 0.5f) * 30;
      const float at[3] = { r.at[0] + r.out[0] * out - r.out[1] * along, r.at[1] - out * 0.05f, r.at[2] + r.out[1] * out + r.out[0] * along }, own = Any(), turn = Any() * 6.2831853f, c = cosf(turn), k = sinf(turn), flat = 0.55f + 0.40f * Any(), long_ = 0.70f + 0.6f * Any(), bright = 0.75f + 0.5f * Any();
      const WORD first = (WORD)points.size();
      const DWORD tone = Pack(0.36f * bright, 0.315f * bright, 0.245f * bright, r.light);
      for (const auto& v : kBall) {
        const float s = size * (0.66f + 0.60f * Any()), x = v[0] * s * long_, y = v[1] * s * flat, z = v[2] * s;
        points.push_back({ at[0] + x * c - z * k, at[1] + y + size * flat * 0.22f, at[2] + x * k + z * c, Pack((v[0] * c - v[2] * k) * 0.5f + 0.5f, v[1] / flat * 0.35f + 0.5f, (v[0] * k + v[2] * c) * 0.5f + 0.5f, 0.35f + v[1] * 0.65f), Pack(0, 0, 0, own), tone });
      }
      for (BYTE side : kSides) corners.push_back(first + side);
    }
  }
  // a third of the square is enough for a whole forest
  heap.forest = std::min(floor_ / 300, 1.0f);
  heap.count = (UINT)points.size();
  heap.triangles = (UINT)corners.size() / 3;
  if (!heap.triangles) return;
  void* to = nullptr;
  const UINT bytes = (UINT)(points.size() * sizeof(LitterPoint)), more = (UINT)(corners.size() * sizeof(WORD));
  bool fine = SUCCEEDED(device->CreateVertexBuffer(bytes, D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &heap.points, nullptr)) && SUCCEEDED(heap.points->Lock(0, bytes, &to, 0));
  if (fine) { memcpy(to, points.data(), bytes); heap.points->Unlock(); }
  fine = fine && SUCCEEDED(device->CreateIndexBuffer(more, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_DEFAULT, &heap.corners, nullptr)) && SUCCEEDED(heap.corners->Lock(0, more, &to, 0));
  if (fine) { memcpy(to, corners.data(), more); heap.corners->Unlock(); }
  else { Clear(heap); heap.triangles = 0; }
}

bool Litter_Near(IDirect3DDevice9* device, const Place& place) {
  const unsigned world = Scene_World();
  if (!world) return false;
  if (world != g_litterWorld) { Litter_Drop(); g_litterWorld = world; }
  const int cx = (int)floorf(place.world[0][3] / kCell), cz = (int)floorf(place.world[2][3] / kCell);
  for (auto it = g_heaps.begin(); it != g_heaps.end();) {
    const int x = (int)(it->first >> 16) - 32768, z = (int)(it->first & 0xFFFF) - 32768;
    if (std::max(abs(x - cx), abs(z - cz)) > 2) { Clear(it->second); it = g_heaps.erase(it); } else ++it;
  }
  bool any = false, made = false;
  float forest = 0;
  for (int x = cx - 1; x <= cx + 1; x++) for (int z = cz - 1; z <= cz + 1; z++) {
    Heap& h = g_heaps[(unsigned)(x + 32768) << 16 | (unsigned)(z + 32768) & 0xFFFF];
    // one new square in each picture
    if (!h.ready && !made) { Strew(device, h, x, z); made = h.triangles > 0; }
    any |= h.triangles > 0;
    forest += h.forest * (x == cx && z == cz ? 0.4f : 0.075f);
  }
  g_forest += (std::min(forest * 1.4f, 1.0f) - g_forest) * 0.02f;
  return any;
}

void Litter_Draw(IDirect3DDevice9* device, IDirect3DVertexShader9* vs, IDirect3DPixelShader9* ps, const View& eye, const Place& place) {
  if (!g_litterLayout) {
    const D3DVERTEXELEMENT9 layout[] = { { 0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 12, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 1 }, { 0, 16, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 2 }, { 0, 20, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 0 }, D3DDECL_END() };
    if (FAILED(device->CreateVertexDeclaration(layout, &g_litterLayout))) return;
  }
  device->SetVertexDeclaration(g_litterLayout);
  device->SetVertexShader(vs);
  device->SetPixelShader(ps);
  device->SetVertexShaderConstantF(3, &eye.nearest, 1);
  device->SetVertexShaderConstantF(33, place.world[0], 8);
  const float set[4] = { kLitterReach, 0, 0, 0 };
  device->SetVertexShaderConstantF(48, set, 1);
  device->SetPixelShaderConstantF(48, set, 1);
  float light[2][4] = {};
  Scene_Light(light[0], light[1]);
  device->SetVertexShaderConstantF(124, light[0], 2);
  for (auto& h : g_heaps) {
    if (!h.second.triangles) continue;
    device->SetStreamSource(0, h.second.points, 0, sizeof(LitterPoint));
    device->SetIndices(h.second.corners);
    device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, h.second.count, 0, h.second.triangles);
  }
}

// the same layout: place = three numbers from 0 to 1
void Litter_Fall(IDirect3DDevice9* device, IDirect3DVertexShader9* vs) {
  const float much = std::clamp((g_forest - 0.35f) * 2, 0.0f, 1.0f);
  if (much <= 0 || !g_litterLayout) return;
  if (!g_falling) {
    std::vector<LitterPoint> points;
    g_litterSeed = 77;
    static const float kKinds[4][3] = { { 0.50f, 0.33f, 0.12f }, { 0.58f, 0.46f, 0.14f }, { 0.40f, 0.42f, 0.14f }, { 0.52f, 0.25f, 0.10f } };
    for (UINT i = 0; i < kFalling; i++) {
      const float at[3] = { Any(), Any(), Any() }, own = Any();
      const float* c = kKinds[(int)(Any() * 3.999f)];
      static const float kEdge[6][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 1, 0 } };
      for (const auto& e : kEdge) points.push_back({ at[0], at[1], at[2], Pack((i + 0.5f) / kFalling, 0, 0, 0), Pack(e[0], e[1], 1, own), Pack(c[0], c[1], c[2], 1) });
    }
    const UINT bytes = (UINT)(points.size() * sizeof(LitterPoint));
    void* to = nullptr;
    if (FAILED(device->CreateVertexBuffer(bytes, D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &g_falling, nullptr)) || FAILED(g_falling->Lock(0, bytes, &to, 0))) { Drop(g_falling); return; }
    memcpy(to, points.data(), bytes);
    g_falling->Unlock();
  }
  device->SetVertexShader(vs);
  const float set[4] = { kLitterReach, much, 0, 0 };
  device->SetVertexShaderConstantF(48, set, 1);
  device->SetPixelShaderConstantF(48, set, 1);
  device->SetStreamSource(0, g_falling, 0, sizeof(LitterPoint));
  device->DrawPrimitive(D3DPT_TRIANGLELIST, 0, kFalling * 2);
}

} // namespace ENGINE
