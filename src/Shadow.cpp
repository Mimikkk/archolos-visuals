// Shadows of the sun. The game draws only what the camera sees, but a tree behind the player throws its shadow as well. So this has a copy
// of the world of its own, in squares, and draws it seen from the sun: once in detail around the player and once wide. Both pictures stay
// until the player has gone some way or the sun has moved, so they cost next to nothing. People move, and are drawn in each picture.

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include "Scene.h"
#include "Shadow.h"

namespace ENGINE {

// Post.cpp
extern bool g_ownProjection;

template <class T> static void Drop(T*& p) { if (p) { p->Release(); p = nullptr; } }

struct Model { IDirect3DVertexBuffer9* buffer = nullptr; UINT triangles = 0; bool ready = false; int points = 0, meshes = 0; unsigned seen = 0; };
static std::unordered_map<unsigned, Model> g_ground;
static std::unordered_map<const void*, Model> g_models;
static unsigned g_world = 0, g_round = 0;

struct Map { IDirect3DTexture9* depth = nullptr; IDirect3DSurface9* surface = nullptr; int size = 0; float rows[3][4] = {}, center[3] = {}, sun[3] = {}; int age = 9999; bool ready = false, dirty = true; };
static Map g_near, g_far, g_people;
static IDirect3DSurface9* g_noColor = nullptr;
static IDirect3DVertexDeclaration9* g_layout = nullptr;
static bool g_failed = false;
static const float kNear = 1700, kFar = 8500, kDeep = 16000;

void Shadow_Drop() {
  for (auto& m : g_ground) Drop(m.second.buffer);
  for (auto& m : g_models) Drop(m.second.buffer);
  g_ground.clear();
  g_models.clear();
  for (Map* m : { &g_near, &g_far, &g_people }) { Drop(m->surface); Drop(m->depth); m->ready = false; m->dirty = true; }
  Drop(g_noColor);
  Drop(g_layout);
  g_failed = false;
}

static bool Make(IDirect3DDevice9* device) {
  if (g_failed) return false;
  if (g_noColor) return true;
  const int sizes[3] = { 2048, 2048, 2048 };
  Map* maps[3] = { &g_near, &g_far, &g_people };
  HRESULT hr = S_OK;
  for (int i = 0; i < 3 && SUCCEEDED(hr); i++) {
    maps[i]->size = sizes[i];
    hr = device->CreateTexture(sizes[i], sizes[i], 1, D3DUSAGE_DEPTHSTENCIL, (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z'), D3DPOOL_DEFAULT, &maps[i]->depth, nullptr);
    if (SUCCEEDED(hr)) maps[i]->depth->GetSurfaceLevel(0, &maps[i]->surface);
  }
  // Direct3D 9 wants a picture as well, even if nobody looks at it
  if (SUCCEEDED(hr) && FAILED(device->CreateRenderTarget(2048, 2048, (D3DFORMAT)MAKEFOURCC('N', 'U', 'L', 'L'), D3DMULTISAMPLE_NONE, 0, FALSE, &g_noColor, nullptr))) hr = device->CreateRenderTarget(2048, 2048, D3DFMT_R5G6B5, D3DMULTISAMPLE_NONE, 0, FALSE, &g_noColor, nullptr);
  const D3DVERTEXELEMENT9 layout[] = { { 0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 12, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
  if (SUCCEEDED(hr)) hr = device->CreateVertexDeclaration(layout, &g_layout);
  if (FAILED(hr)) { Log("no shadows (%08lX)", hr); Shadow_Drop(); g_failed = true; return false; }
  return true;
}

static void Fill(IDirect3DDevice9* device, Model& m, const std::vector<ScenePoint>& points) {
  m.ready = true;
  m.triangles = (UINT)points.size() / 3;
  if (!m.triangles) return;
  const UINT bytes = (UINT)(points.size() * sizeof(ScenePoint));
  void* at = nullptr;
  if (FAILED(device->CreateVertexBuffer(bytes, D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &m.buffer, nullptr)) || FAILED(m.buffer->Lock(0, bytes, &at, 0))) { Drop(m.buffer); m.triangles = 0; return; }
  memcpy(at, points.data(), bytes);
  m.buffer->Unlock();
}

static void Aim(Map& m, const float center[3], const float sun[3], float range) {
  // right and up of the map, across the light
  float r[3] = { sun[2], 0, -sun[0] };
  const float l = std::max(sqrtf(r[0] * r[0] + r[2] * r[2]), 0.0001f);
  r[0] /= l; r[2] /= l;
  const float u[3] = { sun[1] * r[2] - sun[2] * r[1], sun[2] * r[0] - sun[0] * r[2], sun[0] * r[1] - sun[1] * r[0] };
  auto dot = [&](const float* a) { return a[0] * center[0] + a[1] * center[1] + a[2] * center[2]; };
  // whole pixels, or edges crawl when the map moves
  const float pixel = range * 2 / m.size;
  const float x = floorf(dot(r) / pixel) * pixel, y = floorf(dot(u) / pixel) * pixel;
  for (int i = 0; i < 3; i++) {
    m.rows[0][i] = r[i] / range;
    m.rows[1][i] = u[i] / range;
    m.rows[2][i] = -sun[i] / (2 * kDeep);
    m.center[i] = center[i];
    m.sun[i] = sun[i];
  }
  m.rows[0][3] = -x / range;
  m.rows[1][3] = -y / range;
  m.rows[2][3] = 0.5f + dot(sun) / (2 * kDeep);
}

static void DrawMap(IDirect3DDevice9* device, Map& m, float range, const std::vector<SceneThing>& things) {
  Watch watch("draw map");
  device->SetRenderTarget(0, g_noColor);
  device->SetDepthStencilSurface(m.surface);
  const D3DVIEWPORT9 view = { 0, 0, (DWORD)m.size, (DWORD)m.size, 0, 1 };
  device->SetViewport(&view);
  device->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1, 0);
  device->SetVertexShaderConstantF(54, m.rows[0], 3);
  const float one[3][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } };
  device->SetVertexShaderConstantF(50, one[0], 3);
  auto draw = [&](Model& model) {
    if (!model.buffer) return;
    device->SetStreamSource(0, model.buffer, 0, sizeof(ScenePoint));
    device->DrawPrimitive(D3DPT_TRIANGLELIST, 0, model.triangles);
  };
  auto outside = [&](float x, float y, float z, float reach) {
    for (int i = 0; i < 2; i++) if (fabsf(m.rows[i][0] * x + m.rows[i][1] * y + m.rows[i][2] * z + m.rows[i][3]) > 1 + reach / range) return true;
    return false;
  };
  const int reach = (int)ceilf((range + 3000) / kCell), cx = (int)floorf(m.center[0] / kCell), cz = (int)floorf(m.center[2] / kCell);
  for (int x = cx - reach; x <= cx + reach; x++) for (int z = cz - reach; z <= cz + reach; z++) {
    const auto it = g_ground.find((unsigned)(x + 32768) << 16 | (unsigned)(z + 32768) & 0xFFFF);
    if (it != g_ground.end()) draw(it->second);
  }
  for (const SceneThing& t : things) {
    if (outside(t.place[0][3], t.place[1][3], t.place[2][3], 1500)) continue;
    const auto it = g_models.find(t.mesh);
    if (it == g_models.end() || !it->second.buffer) continue;
    device->SetVertexShaderConstantF(50, t.place[0], 3);
    draw(it->second);
  }
  m.age = 0;
  m.ready = true;
  m.dirty = false;
}

bool Shadow_Draw(IDirect3DDevice9* device, IDirect3DVertexShader9* vs, IDirect3DPixelShader9* ps, const Place& place, const float sun[3], ShadowMaps& out) {
  Watch watch("shadow");
  const unsigned world = Scene_World();
  if (!world || !Make(device)) return false;
  if (world != g_world) {
    g_world = world;
    for (auto& m : g_ground) Drop(m.second.buffer);
    for (auto& m : g_models) Drop(m.second.buffer);
    g_ground.clear();
    g_models.clear();
    g_near.dirty = g_far.dirty = true;
    g_near.ready = g_far.ready = g_people.ready = false;
  }
  const float eye[3] = { place.world[0][3], place.world[1][3], place.world[2][3] };
  // a little ahead: most of what is seen is in front of the camera
  float near_[3], far_[3];
  for (int i = 0; i < 3; i++) { near_[i] = eye[i] + place.world[i][2] * 900; far_[i] = eye[i] + place.world[i][2] * 4500; }

  // new squares, a few in each picture
  static std::vector<ScenePoint> points;
  int made = 0;
  const int cx = (int)floorf(eye[0] / kCell), cz = (int)floorf(eye[2] / kCell);
  for (int ring = 0; ring <= 6 && made < 4; ring++) for (int x = cx - ring; x <= cx + ring; x++) for (int z = cz - ring; z <= cz + ring; z++) {
    if (std::max(abs(x - cx), abs(z - cz)) != ring || made >= 4) continue;
    Model& m = g_ground[(unsigned)(x + 32768) << 16 | (unsigned)(z + 32768) & 0xFFFF];
    if (m.ready) continue;
    Scene_Cell(x, z, points);
    Fill(device, m, points);
    if (m.buffer) { made++; g_far.dirty = true; if (ring <= 1) g_near.dirty = true; }
  }

  auto moved = [&](const Map& m, const float at[3], float way) {
    float d = 0, s = 0;
    for (int i = 0; i < 3; i++) { d += (m.center[i] - at[i]) * (m.center[i] - at[i]); s += (m.sun[i] - sun[i]) * (m.sun[i] - sun[i]); }
    return d > way * way || s > 0.004f * 0.004f;
  };
  g_near.age++;
  g_far.age++;
  const bool doNear = !g_near.ready || (g_near.dirty && g_near.age > 6) || moved(g_near, near_, 260) || g_near.age > 45;
  // never both in one picture, except at the beginning
  const bool doFar = !g_far.ready || ((!doNear || g_far.age > 90) && ((g_far.dirty && g_far.age > 10) || moved(g_far, far_, 1500) || g_far.age > 240));
  if (doNear || doFar) {
    static std::vector<SceneThing> things;
    Scene_Things(doFar ? far_ : near_, (doFar ? kFar : kNear) + 1500, things);
    int fresh = 0;
    g_round++;
    // models that nobody has asked for in a long time
    if (g_round % 64 == 0) for (auto it = g_models.begin(); it != g_models.end();) if (g_round - it->second.seen > 200) { Drop(it->second.buffer); it = g_models.erase(it); } else ++it;
    for (const SceneThing& t : things) {
      Model& m = g_models[t.mesh];
      m.seen = g_round;
      // After a save has been loaded another mesh can have the address of an old one
      if (m.ready && (m.points != t.points || m.meshes != t.parts)) { Drop(m.buffer); m.ready = false; }
      if (m.ready) continue;
      m.points = t.points;
      m.meshes = t.parts;
      if (++fresh > 25) { g_far.dirty = g_near.dirty = true; break; }
      Scene_Mesh(t.mesh, points);
      Fill(device, m, points);
    }
    const bool later = fresh > 25;
    device->SetVertexDeclaration(g_layout);
    device->SetVertexShader(vs);
    device->SetPixelShader(ps);
    device->SetRenderState(D3DRS_ZENABLE, TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    if (doFar) { Aim(g_far, far_, sun, kFar); DrawMap(device, g_far, kFar, things); g_far.dirty = later; }
    if (doNear) { Aim(g_near, near_, sun, kNear); DrawMap(device, g_near, kNear, things); g_near.dirty = later; }
    device->SetRenderState(D3DRS_ZENABLE, FALSE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    device->SetRenderState(D3DRS_COLORWRITEENABLE, 15);
    device->SetDepthStencilSurface(nullptr);
  }
  memcpy(out.near_, g_near.rows, sizeof(out.near_));
  memcpy(out.far_, g_far.rows, sizeof(out.far_));
  out.nearMap = g_near.depth;
  out.farMap = g_far.depth;
  out.people = g_people.depth;
  return g_near.ready && g_far.ready;
}

// ================================================================ people
static IDirect3DSurface9* g_oldTarget = nullptr, * g_oldDepth = nullptr;
static D3DVIEWPORT9 g_oldView{};
static D3DMATRIX g_oldProjection{};
static DWORD g_oldStates[6] = {};
static const D3DRENDERSTATETYPE kStates[6] = { D3DRS_COLORWRITEENABLE, D3DRS_ZWRITEENABLE, D3DRS_ZENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_ALPHATESTENABLE, D3DRS_CULLMODE };

bool Shadow_PersonBegin(IDirect3DDevice9* device, const Place& place) {
  if (!g_near.ready || !g_people.surface || !g_noColor) return false;
  device->GetRenderTarget(0, &g_oldTarget);
  device->GetDepthStencilSurface(&g_oldDepth);
  device->GetViewport(&g_oldView);
  device->GetTransform(D3DTS_PROJECTION, &g_oldProjection);
  const DWORD wanted[6] = { 0, TRUE, D3DZB_TRUE, FALSE, FALSE, D3DCULL_NONE };
  for (int i = 0; i < 6; i++) { device->GetRenderState(kStates[i], &g_oldStates[i]); device->SetRenderState(kStates[i], wanted[i]); }
  device->SetRenderTarget(0, g_noColor);
  device->SetDepthStencilSurface(g_people.surface);
  const D3DVIEWPORT9 view = { 0, 0, (DWORD)g_people.size, (DWORD)g_people.size, 0, 1 };
  device->SetViewport(&view);
  // from the camera to the map: first to the world, then to the light
  D3DMATRIX p{};
  for (int c = 0; c < 3; c++) {
    for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) p.m[i][c] += g_near.rows[c][k] * place.world[k][i];
    p.m[3][c] += g_near.rows[c][3];
  }
  p.m[3][3] = 1;
  g_ownProjection = true;
  device->SetTransform(D3DTS_PROJECTION, &p);
  return true;
}
void Shadow_PersonEnd(IDirect3DDevice9* device) {
  device->SetTransform(D3DTS_PROJECTION, &g_oldProjection);
  g_ownProjection = false;
  device->SetRenderTarget(0, g_oldTarget);
  device->SetDepthStencilSurface(g_oldDepth);
  device->SetViewport(&g_oldView);
  for (int i = 0; i < 6; i++) device->SetRenderState(kStates[i], g_oldStates[i]);
  Drop(g_oldTarget);
  Drop(g_oldDepth);
}
void Shadow_ClearPeople(IDirect3DDevice9* device) {
  if (!g_people.surface) return;
  device->SetRenderTarget(0, g_noColor);
  device->SetDepthStencilSurface(g_people.surface);
  const D3DVIEWPORT9 view = { 0, 0, (DWORD)g_people.size, (DWORD)g_people.size, 0, 1 };
  device->SetViewport(&view);
  device->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1, 0);
  device->SetDepthStencilSurface(nullptr);
}

} // namespace ENGINE
