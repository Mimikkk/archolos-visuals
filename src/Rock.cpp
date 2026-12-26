// Rock and walls with a shape. The cliffs of the game are a few large triangles with a picture of rock on them. Here every triangle is drawn
// once more: the graphics card fills it with a fine pattern of small ones and moves them out as the picture says, see VS_Rock and VS_Wall. The old
// surface stays behind it, so nothing can be seen through a gap, and nobody bumps into anything new.

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include "Scene.h"
#include "Shadow.h"

namespace ENGINE {

template <class T> static void Drop(T*& p) { if (p) { p->Release(); p = nullptr; } }

// one triangle: three corners with direction and light, then what lies at each corner. See VS_Rock
struct RockCorner { float x, y, z, u, v; DWORD turned; };
// rim: what lies at each corner, room: how much free space is in front of it
struct RockPiece { RockCorner c[3]; DWORD rim, room; };
// pieces with the same picture. block: a part of the square, for how fine it is drawn
struct RockBatch { const void* picture; int kind, block; UINT from, count; float low[3], high[3]; bool large; };
struct RockCell { IDirect3DVertexBuffer9* pieces = nullptr, * falls = nullptr; UINT fallCount = 0; std::vector<RockBatch> batches; float low[3], high[3]; bool ready = false; };
static std::unordered_map<unsigned, RockCell> g_rock;
static unsigned g_rockWorld = 0;
static std::unordered_map<unsigned, std::vector<RockFoot>> g_feet;
const std::vector<RockFoot>* Rock_Feet(unsigned key) { const auto it = g_feet.find(key); return it == g_feet.end() ? nullptr : &it->second; }
static IDirect3DVertexDeclaration9* g_rockLayout = nullptr;
// patterns: a triangle in so many steps
static const int kLevels = 7, kSteps[kLevels] = { 64, 32, 16, 8, 4, 2, 1 };
struct Pattern { IDirect3DVertexBuffer9* points = nullptr; IDirect3DIndexBuffer9* corners = nullptr; UINT count = 0, triangles = 0; };
static Pattern g_patterns[kLevels];
static const float kLongest = 260;
static const int kRockCells = 10;

void Rock_Drop() {
  for (auto& c : g_rock) { Drop(c.second.pieces); Drop(c.second.falls); }
  g_rock.clear();
  for (auto& p : g_patterns) { Drop(p.points); Drop(p.corners); }
  Drop(g_rockLayout);
}

static bool MakePatterns(IDirect3DDevice9* device) {
  if (g_patterns[kLevels - 1].corners) return true;
  for (int i = 0; i < kLevels; i++) {
    Pattern& p = g_patterns[i];
    const int n = kSteps[i];
    std::vector<float> points;
    std::vector<WORD> corners;
    for (int y = 0; y <= n; y++) for (int x = 0; x <= n - y; x++) { points.push_back((float)x / n); points.push_back((float)y / n); }
    auto at = [&](int x, int y) { return (WORD)(y * (n + 1) - y * (y - 1) / 2 + x); };
    for (int y = 0; y < n; y++) for (int x = 0; x < n - y; x++) {
      for (WORD k : { at(x, y), at(x + 1, y), at(x, y + 1) }) corners.push_back(k);
      if (x < n - y - 1) for (WORD k : { at(x + 1, y), at(x + 1, y + 1), at(x, y + 1) }) corners.push_back(k);
    }
    p.count = (UINT)points.size() / 2;
    p.triangles = (UINT)corners.size() / 3;
    void* to = nullptr;
    const UINT a = (UINT)points.size() * 4, b = (UINT)corners.size() * 2;
    if (FAILED(device->CreateVertexBuffer(a, D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &p.points, nullptr)) || FAILED(p.points->Lock(0, a, &to, 0))) return false;
    memcpy(to, points.data(), a);
    p.points->Unlock();
    if (FAILED(device->CreateIndexBuffer(b, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_DEFAULT, &p.corners, nullptr)) || FAILED(p.corners->Lock(0, b, &to, 0))) return false;
    memcpy(to, corners.data(), b);
    p.corners->Unlock();
  }
  return true;
}

static DWORD PackTurned(const float n[3], float light) {
  auto b = [](float x) { return (DWORD)(std::clamp(x, 0.0f, 1.0f) * 255 + 0.5f); };
  return b(light) << 24 | b(n[0] * 0.5f + 0.5f) << 16 | b(n[1] * 0.5f + 0.5f) << 8 | b(n[2] * 0.5f + 0.5f);
}

// Building a square takes up to 40 ms. The game only copies the polygons, another thread builds, and the game takes what is ready
struct RockJob { unsigned world, key; int x, z; RockSource from; std::vector<RockPiece> pieces; std::vector<RockBatch> batches; std::vector<RockFoot> feet; std::vector<float> falls; float low[3], high[3]; };
static void BuildRock(RockJob& cell) {
  const int cx = cell.x, cz = cell.z;
  static std::vector<RockTriangle> from, todo;
  static std::vector<float> obstacles, water;
  Scene_Rock(cell.from, from, obstacles, water, cell.feet, cell.falls);
  if (from.empty()) return;
  static std::unordered_map<unsigned long long, std::vector<float>> boxes;
  boxes.clear();
  auto box = [](float x, float y, float z) { return (unsigned long long)((int)floorf(x / 420) & 0xFFFFF) << 40 | (unsigned long long)((int)floorf(y / 420) & 0xFFFFF) << 20 | (unsigned long long)((int)floorf(z / 420) & 0xFFFFF); };
  for (size_t i = 0; i < obstacles.size(); i += 3) { auto& b = boxes[box(obstacles[i], obstacles[i + 1], obstacles[i + 2])]; if (b.size() < 90) b.insert(b.end(), &obstacles[i], &obstacles[i] + 3); }
  static std::unordered_map<unsigned long long, std::vector<float>> falls;
  falls.clear();
  for (size_t i = 0; i < water.size(); i += 3) { auto& b = falls[box(water[i], water[i + 1], water[i + 2])]; if (b.size() < 300) b.insert(b.end(), &water[i], &water[i] + 3); }
  // up to 4 m: how far something is that lies in front of this place
  auto room = [&](const RockPoint& p) {
    float best = 400;
    if (!falls.empty()) for (int x = -1; x <= 1; x++) for (int y = -1; y <= 1; y++) for (int z = -1; z <= 1; z++) {
      const auto b = falls.find(box(p.at[0] + x * 420, p.at[1] + y * 420, p.at[2] + z * 420));
      if (b == falls.end()) continue;
      for (size_t i = 0; i < b->second.size(); i += 3) { const float d[3] = { b->second[i] - p.at[0], b->second[i + 1] - p.at[1], b->second[i + 2] - p.at[2] }; if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 460.0f * 460.0f) return 0.0f; }
    }
    if (boxes.empty()) return best;
    for (int x = -1; x <= 1; x++) for (int y = -1; y <= 1; y++) for (int z = -1; z <= 1; z++) {
      const auto b = boxes.find(box(p.at[0] + x * 420, p.at[1] + y * 420, p.at[2] + z * 420));
      if (b == boxes.end()) continue;
      for (size_t i = 0; i < b->second.size(); i += 3) {
        const float d[3] = { b->second[i] - p.at[0], b->second[i + 1] - p.at[1], b->second[i + 2] - p.at[2] }, l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (l < best && d[0] * p.turned[0] + d[1] * p.turned[1] + d[2] * p.turned[2] > l * 0.10f) best = l;
      }
    }
    return best;
  };
  struct Piece { RockPiece piece; const void* picture; int kind, block; };
  static std::vector<Piece> all;
  all.clear();
  for (const RockTriangle& t : from) {
    todo.assign(1, t);
    for (int guard = 0; !todo.empty() && guard < 4000; guard++) {
      const RockTriangle a = todo.back();
      todo.pop_back();
      int longest = 0;
      float most = 0;
      for (int i = 0; i < 3; i++) {
        const RockPoint& p = a.p[i], & q = a.p[(i + 1) % 3];
        const float l = (p.at[0] - q.at[0]) * (p.at[0] - q.at[0]) + (p.at[1] - q.at[1]) * (p.at[1] - q.at[1]) + (p.at[2] - q.at[2]) * (p.at[2] - q.at[2]);
        if (l > most) { most = l; longest = i; }
      }
      // Always the longest edge in its middle: the neighbour does the same with it, and no gap opens
      if (most > kLongest * kLongest) {
        const int i = longest, j = (i + 1) % 3, k = (i + 2) % 3;
        RockPoint m{};
        const RockPoint& p = a.p[i], & q = a.p[j];
        float l = 0;
        for (int c = 0; c < 3; c++) { m.at[c] = (p.at[c] + q.at[c]) / 2; m.turned[c] = p.turned[c] + q.turned[c]; l += m.turned[c] * m.turned[c]; }
        l = std::max(sqrtf(l), 0.001f);
        for (float& c : m.turned) c /= l;
        m.u = (p.u + q.u) / 2; m.v = (p.v + q.v) / 2; m.light = (p.light + q.light) / 2;
        // a border of the rock stays one, a new edge is none
        m.rim = a.edge[i];
        RockTriangle b = a, d = a;
        b.p[0] = p; b.p[1] = m; b.p[2] = a.p[k]; b.edge[0] = a.edge[i]; b.edge[1] = 0; b.edge[2] = a.edge[k];
        d.p[0] = m; d.p[1] = q; d.p[2] = a.p[k]; d.edge[0] = a.edge[i]; d.edge[1] = a.edge[j]; d.edge[2] = 0;
        todo.push_back(b);
        todo.push_back(d);
        continue;
      }
      Piece piece{};
      float mx = 0, mz = 0;
      for (int i = 0; i < 3; i++) {
        const RockPoint& p = a.p[i];
        piece.piece.c[i] = { p.at[0], p.at[1], p.at[2], p.u, p.v, PackTurned(p.turned, p.light) };
        mx += p.at[0] / 3; mz += p.at[2] / 3;
      }
      auto r = [&](int i) { return (DWORD)(a.p[i].rim == 1 ? 255 : a.p[i].rim == 2 ? 128 : a.p[i].rim == 3 ? 64 : 0); };
      piece.piece.rim = r(0) << 16 | r(1) << 8 | r(2);
      DWORD free_[3];
      for (int i = 0; i < 3; i++) free_[i] = a.kind != SHAPE_ROCK ? 255 : (DWORD)(std::clamp((room(a.p[i]) - 40) / 360, 0.0f, 1.0f) * 255);
      piece.piece.room = free_[0] << 16 | free_[1] << 8 | free_[2];
      piece.picture = a.picture;
      piece.kind = a.kind;
      const int bx = std::clamp((int)((mx - cx * kCell) / kCell * 3), 0, 2), bz = std::clamp((int)((mz - cz * kCell) / kCell * 3), 0, 2);
      piece.block = (bx + bz * 3) * 2 + (most < 125 * 125 ? 1 : 0);
      all.push_back(piece);
    }
  }
  std::sort(all.begin(), all.end(), [](const Piece& a, const Piece& b) { return a.picture != b.picture ? a.picture < b.picture : a.block < b.block; });
  cell.pieces.resize(all.size());
  for (int c = 0; c < 3; c++) { cell.low[c] = 1e9f; cell.high[c] = -1e9f; }
  for (size_t i = 0; i < all.size(); i++) {
    cell.pieces[i] = all[i].piece;
    if (cell.batches.empty() || cell.batches.back().picture != all[i].picture || cell.batches.back().block != all[i].block) cell.batches.push_back({ all[i].picture, all[i].kind, all[i].block, (UINT)i, 0, { 1e9f, 1e9f, 1e9f }, { -1e9f, -1e9f, -1e9f }, all[i].block % 2 == 0 });
    RockBatch& b = cell.batches.back();
    b.count++;
    for (const RockCorner& k : all[i].piece.c) {
      const float at[3] = { k.x, k.y, k.z };
      for (int c = 0; c < 3; c++) { b.low[c] = std::min(b.low[c], at[c]); b.high[c] = std::max(b.high[c], at[c]); cell.low[c] = std::min(cell.low[c], at[c]); cell.high[c] = std::max(cell.high[c], at[c]); }
    }
  }
}

static std::mutex g_lock;
static std::condition_variable g_more;
static std::deque<std::unique_ptr<RockJob>> g_todo, g_done;
// for tests: squares so far, and the ms of the slowest
static int g_built = 0;
static float g_builtTime = 0;
static DWORD WINAPI RockThread(void*) {
  for (;;) {
    std::unique_ptr<RockJob> job;
    { std::unique_lock<std::mutex> hold(g_lock); g_more.wait(hold, [] { return !g_todo.empty(); }); job = std::move(g_todo.front()); g_todo.pop_front(); }
    LARGE_INTEGER a, b, second;
    QueryPerformanceFrequency(&second);
    QueryPerformanceCounter(&a);
    BuildRock(*job);
    job->from = {};
    QueryPerformanceCounter(&b);
    std::lock_guard<std::mutex> hold(g_lock);
    g_built++;
    g_builtTime = std::max(g_builtTime, (b.QuadPart - a.QuadPart) * 1000.0f / second.QuadPart);
    g_done.push_back(std::move(job));
  }
}
bool Rock_Near(IDirect3DDevice9* device, const Place& place) {
  Watch watch("rock near");
  const unsigned world = Scene_World();
  if (!world || !MakePatterns(device)) return false;
  if (world != g_rockWorld) { for (auto& c : g_rock) { Drop(c.second.pieces); Drop(c.second.falls); } g_rock.clear(); g_feet.clear(); g_rockWorld = world; }
  const int cx = (int)floorf(place.world[0][3] / kCell), cz = (int)floorf(place.world[2][3] / kCell);
  for (auto it = g_rock.begin(); it != g_rock.end();) {
    const int x = (int)(it->first >> 16) - 32768, z = (int)(it->first & 0xFFFF) - 32768;
    if (std::max(abs(x - cx), abs(z - cz)) > kRockCells + 1) { Drop(it->second.pieces); Drop(it->second.falls); g_feet.erase(it->first); it = g_rock.erase(it); } else ++it;
  }
  static HANDLE thread = CreateThread(nullptr, 0, RockThread, nullptr, 0, nullptr);
  if (!thread) return false;
  static bool slow = SetThreadPriority(thread, THREAD_PRIORITY_BELOW_NORMAL);
  // what is ready
  for (int n = 0; n < 4; n++) {
    std::unique_ptr<RockJob> job;
    { std::lock_guard<std::mutex> hold(g_lock); if (g_done.empty()) break; job = std::move(g_done.front()); g_done.pop_front(); }
    const auto cell = g_rock.find(job->key);
    if (job->world != world || cell == g_rock.end()) continue;
    if (!job->falls.empty()) {
      RockCell& w = cell->second;
      const UINT size = (UINT)(job->falls.size() * sizeof(float));
      void* into = nullptr;
      Drop(w.falls);
      if (SUCCEEDED(device->CreateVertexBuffer(size, D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &w.falls, nullptr)) && SUCCEEDED(w.falls->Lock(0, size, &into, 0))) { memcpy(into, job->falls.data(), size); w.falls->Unlock(); w.fallCount = (UINT)job->falls.size() / 18; }
      else Drop(w.falls);
    }
    if (job->pieces.empty()) continue;
    // only near squares have grass and stones, and a square that is new gets its feet from here
    if (!job->feet.empty()) { g_feet[job->key] = std::move(job->feet); Grass_Again(job->key); Litter_Again(job->key); }
    const UINT bytes = (UINT)(job->pieces.size() * sizeof(RockPiece));
    void* to = nullptr;
    RockCell& c = cell->second;
    Drop(c.pieces);
    if (FAILED(device->CreateVertexBuffer(bytes, D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &c.pieces, nullptr)) || FAILED(c.pieces->Lock(0, bytes, &to, 0))) { Drop(c.pieces); continue; }
    memcpy(to, job->pieces.data(), bytes);
    c.pieces->Unlock();
    c.batches = std::move(job->batches);
    memcpy(c.low, job->low, 12); memcpy(c.high, job->high, 12);
  }
  size_t waiting = 0;
  { std::lock_guard<std::mutex> hold(g_lock); waiting = g_todo.size(); }
  // new squares, the nearest first. One in each picture
  if (waiting < 3) for (int ring = 0; ring <= kRockCells; ring++) for (int x = cx - ring; x <= cx + ring; x++) for (int z = cz - ring; z <= cz + ring; z++) {
    if (std::max(abs(x - cx), abs(z - cz)) != ring) continue;
    const unsigned key = (unsigned)(x + 32768) << 16 | (unsigned)(z + 32768) & 0xFFFF;
    RockCell& c = g_rock[key];
    if (c.ready) continue;
    c.ready = true;
    auto job = std::make_unique<RockJob>();
    job->world = world; job->key = key; job->x = x; job->z = z;
    if (!Scene_CopyRock(x, z, job->from)) continue;
    { std::lock_guard<std::mutex> hold(g_lock); g_todo.push_back(std::move(job)); }
    g_more.notify_one();
    return true;
  }
  return !g_rock.empty();
}

void Rock_Draw(IDirect3DDevice9* device, IDirect3DVertexShader9* vs, IDirect3DPixelShader9* ps, IDirect3DVertexShader9* wallVs, IDirect3DPixelShader9* wallPs, IDirect3DTexture9* noise, const View& eye, const Place& place, float strength, int height) {
  if (!g_rockLayout) {
    std::vector<D3DVERTEXELEMENT9> l = { { 0, 0, D3DDECLTYPE_FLOAT2, 0, D3DDECLUSAGE_POSITION, 0 } };
    for (WORD i = 0; i < 3; i++) {
      l.push_back({ 1, (WORD)(i * 24), D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_TEXCOORD, (BYTE)(i * 2) });
      l.push_back({ 1, (WORD)(i * 24 + 12), D3DDECLTYPE_FLOAT2, 0, D3DDECLUSAGE_TEXCOORD, (BYTE)(i * 2 + 1) });
      l.push_back({ 1, (WORD)(i * 24 + 20), D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, (BYTE)i });
    }
    l.push_back({ 1, 72, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 3 });
    l.push_back({ 1, 76, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 4 });
    l.push_back(D3DDECL_END());
    if (FAILED(device->CreateVertexDeclaration(l.data(), &g_rockLayout))) return;
  }
  device->SetVertexDeclaration(g_rockLayout);
  device->SetVertexShader(vs);
  device->SetPixelShader(ps);
  device->SetVertexShaderConstantF(3, &eye.nearest, 1);
  device->SetVertexShaderConstantF(33, place.world[0], 8);
  const float set[4] = { 2 * eye.halfHeight / height, strength, (float)kRockCells * kCell, 0 };
  device->SetVertexShaderConstantF(75, set, 1);
  device->SetPixelShaderConstantF(75, set, 1);
  float light[2][4] = {};
  Scene_Light(light[0], light[1]);
  device->SetVertexShaderConstantF(124, light[0], 2);
  for (DWORD s : { (DWORD)D3DVERTEXTEXTURESAMPLER0, (DWORD)9 }) {
    device->SetTexture(s, noise);
    for (auto a : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) device->SetSamplerState(s, a, D3DTADDRESS_WRAP);
    for (auto a : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER }) device->SetSamplerState(s, a, D3DTEXF_LINEAR);
    device->SetSamplerState(s, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
  }
  for (auto a : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) device->SetSamplerState(0, a, D3DTADDRESS_WRAP);
  device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_ANISOTROPIC);
  device->SetSamplerState(0, D3DSAMP_MAXANISOTROPY, 8);
  device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
  device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
  device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
  for (auto a : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) device->SetSamplerState(1, a, D3DTADDRESS_WRAP);
  for (auto a : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER }) device->SetSamplerState(1, a, D3DTEXF_LINEAR);

  const float at[3] = { place.world[0][3], place.world[1][3], place.world[2][3] };
  auto way = [&](const float low[3], const float high[3]) { float d = 0; for (int i = 0; i < 3; i++) { const float o = std::max({ low[i] - at[i], at[i] - high[i], 0.0f }); d += o * o; } return sqrtf(d); };
  // a ball around the box against the four sides of the view
  const float sx = 1 / sqrtf(1 + eye.halfWidth * eye.halfWidth), sy = 1 / sqrtf(1 + eye.halfHeight * eye.halfHeight);
  auto hidden = [&](const float low[3], const float high[3]) {
    float v[3] = {}, r = 0;
    for (int i = 0; i < 3; i++) { const float m = (low[i] + high[i]) / 2 - at[i], h = (high[i] - low[i]) / 2; r += h * h; for (int k = 0; k < 3; k++) v[k] += m * place.world[i][k]; }
    r = sqrtf(r) + 340;
    return v[2] < -r || (fabsf(v[0]) - v[2] * eye.halfWidth) * sx > r || (fabsf(v[1]) - v[2] * eye.halfHeight) * sy > r;
  };
  UINT pieces = 0, triangles = 0, calls = 0, lost = 0;
  const void* last = nullptr;
  IDirect3DTexture9* picture = nullptr;
  bool heightsNow = false;
  // how far stone, roofs and planks stand out, in cm. Beams are done by the pixel shader: their edges are sharper than any mesh
  static const float kHigh[6] = { 0, 16.0f, 7.0f, 0, 14.0f, 6.0f };
  for (DWORD s : { 1, 2 }) {
    const DWORD slot = D3DVERTEXTEXTURESAMPLER0 + s;
    for (auto a : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) device->SetSamplerState(slot, a, D3DTADDRESS_WRAP);
    for (auto a : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER }) device->SetSamplerState(slot, a, D3DTEXF_LINEAR);
  }
  // ZVISUALS_HIGH: for tests, walls stand out so many times as far
  static const float more = [] { char v[8] = {}; return GetEnvironmentVariableA("ZVISUALS_HIGH", v, sizeof(v)) > 0 ? (float)atof(v) : 1.0f; }();
  for (const bool walls : { false, true }) {
  if (walls) { device->SetVertexShader(wallVs); device->SetPixelShader(wallPs); last = nullptr; Post_CliffEnd(eye); }
  else Post_Cliff(place);
  for (auto& c : g_rock) {
    RockCell& cell = c.second;
    if (!cell.pieces || hidden(cell.low, cell.high)) continue;
    const float cellAway = way(cell.low, cell.high);
    // far cliffs are flat, and the game has drawn them already
    if (cellAway > (walls ? 20000 : 3800)) continue;
    for (size_t i = 0; i < cell.batches.size();) {
      const RockBatch& b = cell.batches[i];
      UINT count = b.count;
      size_t next = i + 1;
      // walls of stone keep the look of the game, as the cliffs do
      if ((b.kind != SHAPE_ROCK && b.kind != SHAPE_STONE) != walls || b.kind == SHAPE_BEAMS) { i = next; continue; }
      int level = cellAway > 13000 ? kLevels - 1 : kLevels - 2;
      // far squares: everything with the same picture at once
      if (cellAway > 9000) { while (next < cell.batches.size() && cell.batches[next].picture == b.picture) count += cell.batches[next++].count; }
      else {
        const float d = way(b.low, b.high);
        level = d < 320 ? 0 : d < 1000 ? 1 : d < 2300 ? 2 : d < 4600 ? 3 : 4;
        if (!b.large) level = std::min(level + 1, kLevels - 1);
        if (hidden(b.low, b.high)) { i = next; continue; }
      }
      i = next;
      if (b.picture != last) { last = b.picture; IDirect3DTexture9* heights = nullptr; picture = Post_TextureOf(b.picture, &heights); heightsNow = heights != nullptr; device->SetTexture(0, picture); device->SetTexture(1, heights);
        if (picture) {
          device->SetTexture(D3DVERTEXTEXTURESAMPLER0 + 1, heights);
          device->SetTexture(D3DVERTEXTEXTURESAMPLER0 + 2, picture);
          const float size = Post_WallPicture(picture, b.kind == SHAPE_BEAMS, b.kind == SHAPE_STONE || b.kind == SHAPE_ROCK ? 0 : b.kind == SHAPE_BEAMS ? 3 : 2), wall[4] = { heights ? kHigh[b.kind] * more : 0.5f, b.kind == SHAPE_ROOF ? 1.0f : 0.0f, size, 0 };
          device->SetVertexShaderConstantF(76, wall, 1);
          device->SetPixelShaderConstantF(76, wall, 1);
        } }
      if (!picture || !heightsNow) { lost += count; continue; }
      const Pattern& p = g_patterns[level];
      device->SetStreamSource(0, p.points, 0, 8);
      device->SetStreamSourceFreq(0, D3DSTREAMSOURCE_INDEXEDDATA | count);
      device->SetStreamSource(1, cell.pieces, b.from * sizeof(RockPiece), sizeof(RockPiece));
      device->SetStreamSourceFreq(1, D3DSTREAMSOURCE_INSTANCEDATA | 1u);
      device->SetIndices(p.corners);
      device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, p.count, 0, p.triangles);
      pieces += count; triangles += count * p.triangles; calls++;
    }
  }
  }
  device->SetStreamSourceFreq(0, 1);
  device->SetStreamSourceFreq(1, 1);
  device->SetStreamSource(1, nullptr, 0, 0);
  static int told = 0;
  static const bool test = GetEnvironmentVariableA("ZVISUALS_TEST", nullptr, 0) > 0;
  if (test && ++told % 140 == 0) {
    size_t bytes = 0;
    for (auto& c : g_rock) for (auto& b : c.second.batches) bytes += b.count * sizeof(RockPiece);
    Log("TEST rock: %u pieces, %u triangles, %u calls, %u KB, %u without a picture, %d squares, slowest %.1f ms", pieces, triangles, calls, (unsigned)(bytes / 1024), lost, g_built, g_builtTime);
  }
}

bool Falls_Any() { for (auto& c : g_rock) if (c.second.falls) return true; return false; }
void Falls_Draw(IDirect3DDevice9* device, IDirect3DVertexShader9* vs, IDirect3DPixelShader9* ps, IDirect3DTexture9* noise, const View& eye, const Place& place, int height) {
  static IDirect3DVertexDeclaration9* layout = nullptr;
  static IDirect3DDevice9* owner = nullptr;
  if (owner != device) { layout = nullptr; owner = device; }
  const D3DVERTEXELEMENT9 elements[] = { { 0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 12, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
  if (!layout && FAILED(device->CreateVertexDeclaration(elements, &layout))) return;
  device->SetVertexDeclaration(layout);
  device->SetVertexShader(vs);
  device->SetPixelShader(ps);
  device->SetVertexShaderConstantF(3, &eye.nearest, 1);
  device->SetVertexShaderConstantF(33, place.world[0], 8);
  const float set[4] = { 2 * eye.halfHeight / height, 1, 0, 0 };
  float light[2][4] = {};
  Scene_Light(light[0], light[1]);
  device->SetPixelShaderConstantF(75, set, 1);
  device->SetPixelShaderConstantF(84, light[0], 2);
  device->SetTexture(9, noise);
  for (auto a : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) device->SetSamplerState(9, a, D3DTADDRESS_WRAP);
  for (auto a : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER }) device->SetSamplerState(9, a, D3DTEXF_LINEAR);
  device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
  device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
  device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
  // the light of the shaders lies on the water and not on the rock behind it
  for (auto& c : g_rock) if (c.second.falls) {
    device->SetStreamSource(0, c.second.falls, 0, 24);
    device->DrawPrimitive(D3DPT_TRIANGLELIST, 0, c.second.fallCount);
  }
  device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
}

} // namespace ENGINE
