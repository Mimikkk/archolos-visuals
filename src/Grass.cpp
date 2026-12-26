// Grass. Tufts stand wherever the ground has a picture of grass or of a forest floor. They take the tone of that picture and the light that
// the world has there. They are drawn before the light of the shaders, so sun, shadows, lamps and fog work on them as on everything else.
// Whoever walks through them bends them aside. The picture is painted by art\grass.py.

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <unordered_map>
#include "Scene.h"
#include "Shadow.h"

namespace ENGINE {

template <class T> static void Drop(T*& p) { if (p) { p->Release(); p = nullptr; } }

// The root. pack: corner + 4 x kind of the tuft, a number that is different for each tuft, direction, how far it stands from its card's middle.
// tone: color of the ground, alpha: how much light there is
struct GrassCorner { float x, y, z; DWORD pack, tone; };
// the tufts that can be seen from the greatest distance come first. far_: how many of them are seen from more than 27 m
struct Field { IDirect3DVertexBuffer9* buffer = nullptr; UINT tufts = 0, far_ = 0; bool ready = false; };
// corners of two cards that cross, for so many tufts at once
static const UINT kTogether = 8000;
static IDirect3DIndexBuffer9* g_corners = nullptr;
static std::unordered_map<unsigned, Field> g_fields;
static IDirect3DVertexDeclaration9* g_layout = nullptr;
static unsigned g_world = 0;
static const float kReach = 5600;
static IDirect3DTexture9* g_picture = nullptr;

void Grass_Drop() {
  for (auto& f : g_fields) Drop(f.second.buffer);
  g_fields.clear();
  Drop(g_layout);
  Drop(g_picture);
  Drop(g_corners);
}

// the same numbers for the same place every time
static unsigned g_seed = 1;
static float Chance() { g_seed = g_seed * 1664525u + 1013904223u; return (g_seed >> 8) / 16777216.0f; }

void Grass_Again(unsigned key) { const auto it = g_fields.find(key); if (it != g_fields.end()) it->second.ready = false; }
// Growing the grass of a square takes up to 14 ms. The game only copies what is there, another thread does the rest
struct GrassJob {
  unsigned world, key; int cx, cz; float sea;
  std::vector<GrassGround> ground; std::vector<Standing> things; std::vector<RockFoot> feet;
  std::vector<GrassCorner> corners; UINT tufts = 0, far_ = 0;
};
static std::mutex g_lock;
static std::condition_variable g_more;
static std::deque<std::unique_ptr<GrassJob>> g_todo, g_done;
static void Grow(GrassJob& job) {
  auto& corners = job.corners;
  const auto& ground = job.ground;
  const auto& things = job.things;
  const int cx = job.cx, cz = job.cz;
  corners.clear();
  g_seed = (unsigned)(cx * 7919 + cz * 104729) | 1;
  float rest = 0;
  for (const GrassGround& g : ground) {
    const float a[3] = { g.p[1][0] - g.p[0][0], g.p[1][1] - g.p[0][1], g.p[1][2] - g.p[0][2] }, b[3] = { g.p[2][0] - g.p[0][0], g.p[2][1] - g.p[0][1], g.p[2][2] - g.p[0][2] };
    const float n[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
    // one tuft for so many square cm
    const float wanted = 0.5f * sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) / 390 * g.dense + rest;
    const int count = (int)wanted;
    rest = wanted - count;
    for (int i = 0; i < count && corners.size() < 480000; i++) {
      float s = Chance(), t = Chance();
      if (s + t > 1) { s = 1 - s; t = 1 - t; }
      const float at[3] = { g.p[0][0] + a[0] * s + b[0] * t, g.p[0][1] + a[1] * s + b[1] * t, g.p[0][2] + a[2] * s + b[2] * t };
      const float chance = Chance(), turn = Chance() * 6.2831853f;
      if (at[1] < job.sea + 60) continue;
      bool taken = false;
      for (const Standing& t : things) {
        // round inside of the box, with a little room for the blades
        const float dx = (at[0] - (t.low[0] + t.high[0]) / 2) / ((t.high[0] - t.low[0]) / 2 + 12), dz = (at[2] - (t.low[2] + t.high[2]) / 2) / ((t.high[2] - t.low[2]) / 2 + 12);
        if (dx * dx + dz * dz < 1 && at[1] > t.low[1] - 60 && at[1] < t.high[1] + 10 && t.low[1] < at[1] + 60) { taken = true; break; }
      }
      const float kind = Chance(), light = g.light[0] + (g.light[1] - g.light[0]) * s + (g.light[2] - g.light[0]) * t;
      if (taken) continue;
      // 0 = meadow, 1 = high with ears, 2 = forest floor, 3 = dry
      // Plants stand in groups. 4 = fern, 5 = broad leaves, 6 = flowers, 7 = nettles
      const float group = 0.5f + 0.5f * sinf(at[0] / 310 + 2.1f * sinf(at[2] / 430)) * sinf(at[2] / 270 + 1.7f * sinf(at[0] / 520 + 1)), special = Chance();
      int which = g.forest ? (kind < 0.72f ? 2 : 0) : kind < At(84, 74) / 100.0f ? 0 : kind < 0.93f ? 1 : 3;
      if (special < 0.012f + 0.10f * group * group * group) which = g.forest ? (kind < 0.42f ? 4 : kind < 0.85f ? 5 : 7) : kind < 0.55f ? 6 : kind < 0.85f ? 5 : 7;
      const DWORD tone = D3DCOLOR_COLORVALUE(g.color[0], g.color[1], g.color[2], std::clamp(light, 0.0f, 1.0f));
      for (int card = 0; card < 2; card++) for (DWORD corner = 0; corner < 4; corner++) {
        const DWORD way = (DWORD)(fmodf(turn / 6.2831853f + card * 0.27f, 1.0f) * 255);
        corners.push_back({ at[0], at[1], at[2], D3DCOLOR_ARGB(0, way, (DWORD)(chance * 255), corner + 4 * which), tone });
      }
    }
  }
  // where rock and ground meet, and on its upper edge
  for (const RockFoot& r : job.feet) {
    const int many = r.top ? 3 : Chance() < 0.55f ? 2 : 1;
    for (int i = 0; i < many && corners.size() < 480000; i++) {
      const float out = r.top ? -28 + 40 * Chance() : 22 + 75 * Chance() * Chance(), chance = Chance(), turn = Chance(), kind = Chance(), along = (Chance() - 0.5f) * 26;
      const float at[3] = { r.at[0] + r.out[0] * out - r.out[1] * along, r.at[1] - (r.top ? 3 : 4), r.at[2] + r.out[1] * out + r.out[0] * along };
      const int which = r.top ? (kind < 0.55f ? 0 : 1) : kind < 0.20f ? 4 : kind < 0.36f ? 5 : kind < 0.42f ? 7 : kind < 0.75f ? 2 : 0;
      const DWORD tone = D3DCOLOR_COLORVALUE(0.30f, 0.32f, 0.16f, std::clamp(r.light, 0.0f, 1.0f));
      for (int card = 0; card < 2; card++) for (DWORD corner = 0; corner < 4; corner++) corners.push_back({ at[0], at[1], at[2], D3DCOLOR_ARGB(0, (DWORD)(fmodf(turn + card * 0.27f, 1.0f) * 255), (DWORD)(chance * 255), corner + 4 * which), tone });
    }
  }
  job.tufts = (UINT)corners.size() / 8;
  struct Tuft { GrassCorner c[8]; };
  auto* tuft = (Tuft*)corners.data();
  auto own = [](const Tuft& t) { return fmodf((t.c[0].pack >> 8 & 255) / 255.0f * 13.7f, 1.0f); };
  auto* middle = std::partition(tuft, tuft + job.tufts, [&](const Tuft& t) { return own(t) > 0.52f; });
  job.far_ = (UINT)(middle - tuft);
}
static DWORD WINAPI GrassThread(void*) {
  for (;;) {
    std::unique_ptr<GrassJob> job;
    { std::unique_lock<std::mutex> hold(g_lock); g_more.wait(hold, [] { return !g_todo.empty(); }); job = std::move(g_todo.front()); g_todo.pop_front(); }
    Grow(*job);
    std::lock_guard<std::mutex> hold(g_lock);
    g_done.push_back(std::move(job));
  }
}
// true: there is something to grow
static bool Plant(Field& field, int cx, int cz) {
  Watch watch("grass");
  field.ready = true;
  auto job = std::make_unique<GrassJob>();
  job->world = g_world; job->cx = cx; job->cz = cz; job->sea = Scene_Sea();
  job->key = (unsigned)(cx + 32768) << 16 | (unsigned)(cz + 32768) & 0xFFFF;
  Scene_Grass(cx, cz, job->ground);
  if (const auto* feet = Rock_Feet(job->key)) job->feet = *feet;
  if (job->ground.empty() && job->feet.empty()) { Drop(field.buffer); field.tufts = field.far_ = 0; return false; }
  if (!job->ground.empty()) Scene_Standing(cx, cz, job->things);
  { std::lock_guard<std::mutex> hold(g_lock); g_todo.push_back(std::move(job)); }
  g_more.notify_one();
  return true;
}
// the old grass of the square stays until the new one is there
static void Upload(IDirect3DDevice9* device, Field& field, const GrassJob& job) {
  Watch watch("grass upload");
  Drop(field.buffer);
  field.tufts = job.tufts;
  field.far_ = job.far_;
  const auto& corners = job.corners;
  static const bool test = GetEnvironmentVariableA("ZVISUALS_NAMES", nullptr, 0) > 0;
  if (test) Log("TEST grass in %d %d: %u triangles, %u things, %u tufts", job.cx, job.cz, (unsigned)job.ground.size(), (unsigned)job.things.size(), field.tufts);
  if (!field.tufts) return;
  const UINT bytes = (UINT)(corners.size() * sizeof(GrassCorner));
  void* to = nullptr;
  if (FAILED(device->CreateVertexBuffer(bytes, D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &field.buffer, nullptr)) || FAILED(field.buffer->Lock(0, bytes, &to, 0))) { Drop(field.buffer); field.tufts = 0; return; }
  memcpy(to, corners.data(), bytes);
  field.buffer->Unlock();
}

bool Grass_Near(IDirect3DDevice9* device, const Place& place) {
  const unsigned world = Scene_World();
  static bool failed = false;
  if (!world || failed) return false;
  if (!g_picture && !(g_picture = Painted(device, "GRASS"))) { failed = true; return false; }
  if (world != g_world) { Grass_Drop(); g_world = world; }
  const int cx = (int)floorf(place.world[0][3] / kCell), cz = (int)floorf(place.world[2][3] / kCell);
  // away with what is far behind
  for (auto it = g_fields.begin(); it != g_fields.end();) {
    const int x = (int)(it->first >> 16) - 32768, z = (int)(it->first & 0xFFFF) - 32768;
    if (std::max(abs(x - cx), abs(z - cz)) > 3) { Drop(it->second.buffer); it = g_fields.erase(it); } else ++it;
  }
  static HANDLE thread = CreateThread(nullptr, 0, GrassThread, nullptr, 0, nullptr);
  if (!thread) { failed = true; return false; }
  static bool slow = SetThreadPriority(thread, THREAD_PRIORITY_BELOW_NORMAL);
  // one in each picture
  std::unique_ptr<GrassJob> grown;
  { std::lock_guard<std::mutex> hold(g_lock); if (!g_done.empty()) { grown = std::move(g_done.front()); g_done.pop_front(); } }
  if (grown && grown->world == world) { const auto it = g_fields.find(grown->key); if (it != g_fields.end()) Upload(device, it->second, *grown); }
  bool any = false, made = false;
  for (int ring = 0; ring <= 2; ring++) for (int x = cx - ring; x <= cx + ring; x++) for (int z = cz - ring; z <= cz + ring; z++) {
    if (std::max(abs(x - cx), abs(z - cz)) != ring) continue;
    Field& f = g_fields[(unsigned)(x + 32768) << 16 | (unsigned)(z + 32768) & 0xFFFF];
    // one new field in each picture
    if (!f.ready && !made) made = Plant(f, x, z);
    any |= f.buffer != nullptr;
  }
  return any;
}

void Grass_Draw(IDirect3DDevice9* device, IDirect3DVertexShader9* vs, IDirect3DPixelShader9* ps, const View& eye, const Place& place, float strength) {
  if (!g_layout) {
    const D3DVERTEXELEMENT9 layout[] = { { 0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 12, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 1 }, { 0, 16, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 0 }, D3DDECL_END() };
    if (FAILED(device->CreateVertexDeclaration(layout, &g_layout))) return;
  }
  if (!g_corners) {
    WORD* to = nullptr;
    if (FAILED(device->CreateIndexBuffer(kTogether * 12 * 2, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_DEFAULT, &g_corners, nullptr)) || FAILED(g_corners->Lock(0, 0, (void**)&to, 0))) { Drop(g_corners); return; }
    for (UINT i = 0; i < kTogether * 2; i++) for (int k : { 0, 1, 2, 0, 2, 3 }) *to++ = (WORD)(i * 4 + k);
    g_corners->Unlock();
  }
  device->SetIndices(g_corners);
  device->SetVertexDeclaration(g_layout);
  device->SetVertexShader(vs);
  device->SetPixelShader(ps);
  device->SetVertexShaderConstantF(3, &eye.nearest, 1);
  device->SetVertexShaderConstantF(33, place.world[0], 8);
  const float set[4] = { kReach, strength, (float)At(1, 0), 0 };
  device->SetVertexShaderConstantF(48, set, 1);
  float feet[24][4] = {}, light[2][4] = {}, speed[8] = {};
  const float at[3] = { place.world[0][3], place.world[1][3], place.world[2][3] };
  Scene_Feet(at, feet, speed);
  Scene_Items(at, feet + 8);
  device->SetVertexShaderConstantF(100, feet[0], 24);
  Scene_Light(light[0], light[1]);
  device->SetVertexShaderConstantF(124, light[0], 2);
  device->SetTexture(0, g_picture);
  device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_ANISOTROPIC);
  device->SetSamplerState(0, D3DSAMP_MAXANISOTROPY, 4);
  device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
  device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
  device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
  for (auto s : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) device->SetSamplerState(0, s, D3DTADDRESS_CLAMP);
  for (auto& f : g_fields) {
    if (!f.second.buffer) continue;
    device->SetStreamSource(0, f.second.buffer, 0, sizeof(GrassCorner));
    // how far the square is away
    const float low[2] = { ((int)(f.first >> 16) - 32768) * kCell, ((int)(f.first & 0xFFFF) - 32768) * kCell };
    const float dx = std::max({ low[0] - at[0], at[0] - low[0] - kCell, 0.0f }), dz = std::max({ low[1] - at[2], at[2] - low[1] - kCell, 0.0f });
    const float away = sqrtf(dx * dx + dz * dz);
    if (away > kReach) continue;
    // behind the camera
    if (away > 100 && [&] { for (int k = 0; k < 4; k++) if ((low[0] + (k & 1) * kCell - at[0]) * place.world[0][2] + (low[1] + (k >> 1) * kCell - at[2]) * place.world[2][2] > -1500 * fabsf(place.world[1][2]) - 100) return false; return true; }()) continue;
    const UINT all = away > kReach * 0.48f ? f.second.far_ : f.second.tufts;
    for (UINT from = 0; from < all; from += kTogether) {
      const UINT count = std::min(kTogether, all - from);
      device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, from * 8, 0, count * 8, 0, count * 4);
    }
  }
}

} // namespace ENGINE
