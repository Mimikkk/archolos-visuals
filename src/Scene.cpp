#include <Windows.h>
#include <ZenGin/zGothicAPI.h>
#include "Engine.h"
#include <algorithm>
#include <string>
#include <cmath>
#include <unordered_map>
#include "Scene.h"
#include "Visuals.h"

namespace ENGINE {

static std::unordered_map<unsigned, std::vector<zCPolygon*>> g_cells;
static unsigned Key(int x, int z) { return (unsigned)(x + 32768) << 16 | (unsigned)(z + 32768) & 0xFFFF; }

static bool HasHoles(zCMaterial* m) { return m && m->texture && m->texture->hasAlpha; }
static bool CastsShadow(zCMaterial* m) { return m && m->matGroup != zMAT_GROUP_WATER && m->texture; }

static float g_sea = -1e6f;
float Scene_Sea() { return Scene_World() ? g_sea : -1e6f; }

// The polygons are in the leaves of the tree of the world. A polygon can be in several of them. The nodes above have coarser ones for the
// distance, which are left out
unsigned Scene_World() {
  static zCBspLeaf* known = nullptr;
  static int count = 0;
  static unsigned number = 0;
  zCBspTree* tree = ogame && ogame->GetGameWorld() ? &ogame->GetGameWorld()->bspTree : nullptr;
  if (!tree || !tree->bspRoot || !tree->leafList || tree->numLeafs <= 0) { known = nullptr; g_cells.clear(); return 0; }
  // a new world can get the same address as the one before, so some of its polygons are compared as well
  size_t mark = (size_t)tree->treePolyList * 31 + (size_t)ogame->GetGameWorld();
  for (int i = 0; i < 64; i++) {
    const zCBspLeaf& leaf = tree->leafList[(long long)tree->numLeafs * i / 64];
    mark = mark * 31 + (size_t)(leaf.numPolys > 0 && leaf.polyList ? leaf.polyList[0] : nullptr);
  }
  static size_t before = 0;
  if (tree->leafList == known && tree->numPolys == count && mark == before) return number;
  before = mark;
  known = tree->leafList;
  count = tree->numPolys;
  number++;
  g_cells.clear();
  const ULONGLONG start = GetTickCount64();
  std::vector<zCPolygon*> all;
  for (int l = 0; l < tree->numLeafs; l++) {
    const zCBspLeaf& leaf = tree->leafList[l];
    for (int i = 0; i < leaf.numPolys; i++) if (leaf.polyList && leaf.polyList[i]) all.push_back(leaf.polyList[i]);
  }
  std::sort(all.begin(), all.end());
  all.erase(std::unique(all.begin(), all.end()), all.end());
  // steps of 25 cm. The highest of them with much water: some places have a second sea below the first
  std::unordered_map<int, float> water;
  for (zCPolygon* p : all) if (p->material && p->material->matGroup == zMAT_GROUP_WATER && p->polyNumVert > 2 && p->vertex && fabsf(p->polyPlane.normal[1]) > 0.95f) water[(int)floorf(p->vertex[0]->position[1] / 25)] += p->GetArea() / 10000;
  float most = 0;
  g_sea = -1e6f;
  for (auto& w : water) most = std::max(most, w.second);
  // a world with a little pond has no sea
  if (most > 40000) {
    for (auto& w : water) if (w.second > most * 0.3f) g_sea = std::max(g_sea, w.first * 25 + 12.5f);
    // its exact height: the mean of what lies close to that step
    double sum = 0, area = 0;
    for (zCPolygon* p : all) if (p->material && p->material->matGroup == zMAT_GROUP_WATER && p->polyNumVert > 2 && p->vertex && fabsf(p->polyPlane.normal[1]) > 0.95f && fabsf(p->vertex[0]->position[1] - g_sea) < 13) { const double a = p->GetArea(); sum += a * p->vertex[0]->position[1]; area += a; }
    if (area > 0) g_sea = (float)(sum / area);
  }
  for (zCPolygon* p : all) {
    if (p->polyNumVert < 3 || !p->vertex || p->flags.portalPoly || p->flags.ghostOccluder || !CastsShadow(p->material)) continue;
    const zVEC3& at = p->vertex[0]->position;
    g_cells[Key((int)floorf(at[0] / kCell), (int)floorf(at[2] / kCell))].push_back(p);
  }
  if (GetEnvironmentVariableA("ZVISUALS_NAMES", nullptr, 0) > 0) {
    struct Sum { double area = 0, big = 0; int count = 0, lit = 0; };
    std::unordered_map<std::string, Sum> names;
    for (zCPolygon* p : all) if (p->material && p->material->texture && p->polyNumVert > 2 && fabsf(p->polyPlane.normal[1]) < 0.72f) { const zSTRING name = p->material->texture->GetObjectName(); Sum& s = names[name.ToChar()]; const double a = p->GetArea() / 10000; s.area += a; s.big = std::max(s.big, a); s.count++; s.lit += p->lightmap != nullptr; }
    std::vector<std::pair<std::string, Sum>> list(names.begin(), names.end());
    std::sort(list.begin(), list.end(), [](auto& a, auto& b) { return a.second.area > b.second.area; });
    for (size_t i = 0; i < list.size() && i < 170; i++) Log("TEST steep %8.0f m2 %6d polygons, mean %.1f, biggest %.0f, light maps %d  %s", list[i].second.area, list[i].second.count, list[i].second.area / list[i].second.count, list[i].second.big, list[i].second.lit, list[i].first.c_str());
  }
  Log("world: %u polygons in %u cells, sea at %.1f (%.0f m2), %u ms", (unsigned)all.size(), (unsigned)g_cells.size(), g_sea, most, (unsigned)(GetTickCount64() - start));
  return number;
}

bool Scene_Shore(const float near_[3], float at[3], float out[2]) {
  if (!Scene_World() || g_sea < -9e5f) return false;
  float best = 9000.0f * 9000.0f;
  bool found = false;
  const int cx = (int)floorf(near_[0] / kCell), cz = (int)floorf(near_[2] / kCell);
  for (int x = cx - 3; x <= cx + 3; x++) for (int z = cz - 3; z <= cz + 3; z++) {
    const auto cell = g_cells.find(Key(x, z));
    if (cell == g_cells.end()) continue;
    for (zCPolygon* p : cell->second) {
      const float up = p->polyPlane.normal[1];
      // a beach, not a wall
      if (fabsf(up) < 0.88f || fabsf(up) > 0.998f) continue;
      for (int i = 0; i < p->polyNumVert; i++) {
        const zVEC3& a = p->vertex[i]->position, & b = p->vertex[(i + 1) % p->polyNumVert]->position;
        if ((a[1] > g_sea) == (b[1] > g_sea)) continue;
        const float t = (g_sea - a[1]) / (b[1] - a[1]), px = a[0] + (b[0] - a[0]) * t, pz = a[2] + (b[2] - a[2]) * t;
        const float d = (px - near_[0]) * (px - near_[0]) + (pz - near_[2]) * (pz - near_[2]);
        if (d >= best) continue;
        best = d;
        at[0] = px; at[1] = g_sea; at[2] = pz;
        // downhill
        const float nx = p->polyPlane.normal[0] * (up > 0 ? 1 : -1), nz = p->polyPlane.normal[2] * (up > 0 ? 1 : -1), l = std::max(sqrtf(nx * nx + nz * nz), 0.001f);
        out[0] = nx / l; out[1] = nz / l;
        found = true;
      }
    }
  }
  return found;
}

void Scene_Cell(int x, int z, std::vector<ScenePoint>& out) {
  out.clear();
  const auto cell = g_cells.find(Key(x, z));
  if (cell == g_cells.end()) return;
  for (zCPolygon* p : cell->second) {
    const float leaf = HasHoles(p->material) ? 1.0f : 0.0f;
    for (int i = 2; i < p->polyNumVert; i++) {
      for (int k : { 0, i - 1, i }) {
        const zVEC3& at = p->vertex[k]->position;
        const float u = p->feature ? p->feature[k]->texu : 0, v = p->feature ? p->feature[k]->texv : 0;
        out.push_back({ at[0], at[1], at[2], u, v, leaf });
      }
    }
  }
}

// how much grass grows on a texture
struct Growth { float dense = 0; bool forest = false; };
static Growth Dense(zCMaterial* m) {
  static std::unordered_map<zCTexture*, Growth> known;
  static unsigned world = 0;
  if (world != Scene_World()) { world = Scene_World(); known.clear(); }
  zCTexture* texture = m ? m->texture : nullptr;
  if (!texture || texture->hasAlpha) return {};
  const auto it = known.find(texture);
  if (it != known.end()) return it->second;
  const zSTRING name = texture->GetObjectName();
  const char* text = name.ToChar();
  float dense = 0;
  bool forest = false;
  if (text) {
    if (strstr(text, "GRASS") || strstr(text, "WIESE") || strstr(text, "GRAS") || strstr(text, "MEADOW")) dense = strstr(text, "STONE") ? 0.6f : 1.0f;
    else if (strstr(text, "WALDBODEN") || strstr(text, "WBODEN") || strstr(text, "FORESTGROUND") || strstr(text, "DARKWOOD_BODEN") || strstr(text, "MOSS")) { dense = 0.5f; forest = true; }
    if (strstr(text, "TRANS")) dense *= 0.5f;
    if (strstr(text, "ROOF") || strstr(text, "WALL") || strstr(text, "PATH")) dense = 0;
    // Gothic I calls its paths over grass like that: ..ODPA for the path itself
    if (strstr(text, "ODPA")) dense = 0;
  }
  static const bool test = GetEnvironmentVariableA("ZVISUALS_TEST", nullptr, 0) > 0;
  if (test) Log("TEST grass %.2f on %s", dense, text ? text : "?");
  return known[texture] = { dense, forest };
}
void Scene_Grass(int x, int z, std::vector<GrassGround>& out) {
  out.clear();
  const auto cell = g_cells.find(Key(x, z));
  if (cell == g_cells.end()) return;
  if (GetEnvironmentVariableA("ZVISUALS_NAMES", nullptr, 0) > 0) {
    std::unordered_map<std::string, std::pair<float, float>> names;
    for (zCPolygon* p : cell->second) if (fabsf(p->polyPlane.normal[1]) > 0.6f && p->material->texture) { const zSTRING name = p->material->texture->GetObjectName(); auto& s = names[std::string(name.ToChar()) + (p->flags.sectorPoly ? " sector" : "") + (p->polyPlane.normal[1] < 0 ? " down" : "") + (Dense(p->material).dense > 0 ? " GROWS" : "")]; s.first += p->GetArea() / 10000; s.second = p->vertex[0]->position[1] - g_sea; }
    for (auto& n : names) if (n.second.first > 20) Log("TEST ground %d %d: %.0f m2, %.0f above the sea, %s", x, z, n.second.first, n.second.second, n.first.c_str());
  }
  for (zCPolygon* p : cell->second) {
    const Growth grows = fabsf(p->polyPlane.normal[1]) > 0.72f && !p->flags.sectorPoly ? Dense(p->material) : Growth{};
    if (grows.dense <= 0) continue;
    const zCOLOR color = p->material->color;
    for (int i = 2; i < p->polyNumVert; i++) {
      GrassGround g{ {}, grows.dense, grows.forest, { 1, 1, 1 }, { color.r / 255.0f, color.g / 255.0f, color.b / 255.0f } };
      int n = 0;
      for (int k : { 0, i - 1, i }) { for (int c = 0; c < 3; c++) g.p[n][c] = p->vertex[k]->position[c]; if (p->feature && p->feature[k]) g.light[n] = p->feature[k]->lightStat.r / 255.0f; n++; }
      out.push_back(g);
    }
  }
}

struct Strewn { float stones = 0, leaves = 0; };
static Strewn Lies(zCMaterial* m) {
  static std::unordered_map<zCTexture*, Strewn> known;
  static unsigned world = 0;
  if (world != Scene_World()) { world = Scene_World(); known.clear(); }
  zCTexture* texture = m ? m->texture : nullptr;
  if (!texture || texture->hasAlpha) return {};
  const auto it = known.find(texture);
  if (it != known.end()) return it->second;
  const zSTRING name = texture->GetObjectName();
  const char* text = name.ToChar();
  auto has = [&](std::initializer_list<const char*> parts) { for (const char* p : parts) if (text && strstr(text, p)) return true; return false; };
  Strewn s;
  // houses, roofs and crowns look up as well
  if (!has({ "ROOF", "DACH", "TREE", "BRANCH", "CITY", "MONASTERY", "TILE", "WOOD_", "HOLZ", "DIELEN", "FLOOR", "CUPBOARD", "BARK", "STAIRS", "INSIDE", "HARBOUR", "TEMPLE", "MAYA", "LEATHER", "FLUNDERWATER", "STONEPATH", "SEWERS", "PFLASTER", "COBBLE" })) {
    if (has({ "KIES", "STREAM_GROUND" })) s.stones = 1;
    else if (has({ "PATH", "WEG", "DIRT", "PAIGRASS", "PATGRAS" })) s.stones = 0.55f;
    else if (has({ "GRASSSTONES", "VOLCANO", "ACKER" })) s.stones = 0.40f;
    else if (has({ "MOUNTAIN", "STEIN", "ROCK", "FELS" })) s.stones = 0.30f;
    else if (has({ "WALDBODEN", "WBODEN", "DARKWOOD_BODEN", "FORESTGROUND", "FOREST_GROUND", "WOODGROUND" })) { s.stones = 0.10f; s.leaves = 1; }
    else if (has({ "GROUND", "ERDE", "SOIL", "WASTELAND" })) s.stones = 0.40f;
    else if (has({ "SAND", "STRAND" })) s.stones = 0.12f;
    else if (has({ "GRASS", "GRAS", "WIESE" })) s.stones = 0.05f;
    if (has({ "TRANS_ACKER", "WALDBODEN_TRANS", "KIES_WALD" })) { s.leaves = 0.5f; s.stones = std::max(s.stones, 0.3f); }
  }
  static const bool test = GetEnvironmentVariableA("ZVISUALS_TEST", nullptr, 0) > 0;
  if (test && s.stones > 0) Log("TEST stones %.2f on %s", s.stones, text);
  return known[texture] = s;
}
void Scene_Litter(int x, int z, std::vector<LitterGround>& out) {
  out.clear();
  const auto cell = g_cells.find(Key(x, z));
  if (cell == g_cells.end()) return;
  for (zCPolygon* p : cell->second) {
    if (fabsf(p->polyPlane.normal[1]) < 0.78f || p->flags.sectorPoly || !p->material) continue;
    const Strewn s = Lies(p->material);
    if (s.stones <= 0 && s.leaves <= 0) continue;
    const zCOLOR color = p->material->color;
    for (int i = 2; i < p->polyNumVert; i++) {
      LitterGround g{ {}, s.stones, s.leaves, { 1, 1, 1 }, { color.r / 255.0f, color.g / 255.0f, color.b / 255.0f } };
      int n = 0;
      float high = -1e9f;
      for (int k : { 0, i - 1, i }) { for (int c = 0; c < 3; c++) g.p[n][c] = p->vertex[k]->position[c]; high = std::max(high, g.p[n][1]); if (p->feature && p->feature[k]) g.light[n] = p->feature[k]->lightStat.r / 255.0f; n++; }
      // the bottom of the sea
      if (high > Scene_Sea() - 150) out.push_back(g);
    }
  }
}

// what is rock, by the name of its picture
static bool IsRock(zCMaterial* m) {
  static std::unordered_map<zCTexture*, bool> known;
  static unsigned world = 0;
  if (world != Scene_World()) { world = Scene_World(); known.clear(); }
  zCTexture* texture = m ? m->texture : nullptr;
  if (!texture || texture->hasAlpha) return false;
  const auto it = known.find(texture);
  if (it != known.end()) return it->second;
  const zSTRING name = texture->GetObjectName();
  const char* text = name.ToChar();
  auto has = [&](std::initializer_list<const char*> parts) { for (const char* p : parts) if (text && strstr(text, p)) return true; return false; };
  const bool rock = has({ "NATURE_STEIN", "SURFACE_MOUNTAIN", "SEQ_MOUNTAIN", "NATURESTONE", "NATURE_STONE", "FOREST_STONE", "FOREST_ROCK", "SURFACE_ROCK", "DARKWOOD_STEIN", "FELS", "CAVEWALL", "NATURE_WALL", "FOREST_STEIN", "KM_VOLCANO_0", "DRAGON_VOLCANO", "KM_SURFACE_TRANS" })
    && !has({ "GROUND", "PATH", "TILE", "BRICK" });
  return known[texture] = rock;
}
struct RockVertex { float n[3] = {}; };
struct RockEdge { int rock = 0, other = 0, ground = 0; };
static std::unordered_map<unsigned long long, RockVertex> g_rockVertices;
static std::unordered_map<unsigned long long, RockEdge> g_rockEdges;
// a point is known by its place, to the mm
static unsigned long long Spot(const zVEC3& v) {
  unsigned long long h = 14695981039346656037ull;
  for (int i = 0; i < 3; i++) h = (h ^ (unsigned long long)(long long)floorf(v[i] * 10 + 0.5f)) * 1099511628211ull;
  return h ^ h >> 29;
}
static unsigned long long Between(unsigned long long a, unsigned long long b) { return a < b ? a * 31 + b : b * 31 + a; }
static bool ShapedRock(zCPolygon* p) { return IsRock(p->material) && !p->lightmap && p->feature; }
static void PrepareRock() {
  static unsigned world = 0;
  if (world == Scene_World()) return;
  world = Scene_World();
  g_rockVertices.clear();
  g_rockEdges.clear();
  const ULONGLONG start = GetTickCount64();
  unsigned count = 0;
  for (auto& cell : g_cells) for (zCPolygon* p : cell.second) if (ShapedRock(p)) {
    count++;
    const float area = p->GetArea();
    for (int i = 0; i < p->polyNumVert; i++) {
      const unsigned long long a = Spot(p->vertex[i]->position), b = Spot(p->vertex[(i + 1) % p->polyNumVert]->position);
      RockVertex& v = g_rockVertices[a];
      for (int c = 0; c < 3; c++) v.n[c] += p->polyPlane.normal[c] * area;
      g_rockEdges[Between(a, b)].rock++;
    }
  }
  for (auto& cell : g_cells) for (zCPolygon* p : cell.second) if (!ShapedRock(p) && !HasHoles(p->material)) for (int i = 0; i < p->polyNumVert; i++) {
    const auto e = g_rockEdges.find(Between(Spot(p->vertex[i]->position), Spot(p->vertex[(i + 1) % p->polyNumVert]->position)));
    if (e == g_rockEdges.end()) continue;
    e->second.other++;
    if (fabsf(p->polyPlane.normal[1]) > 0.5f) e->second.ground++;
  }
  Log("rock: %u polygons, %u points, %u ms", count, (unsigned)g_rockVertices.size(), (unsigned)(GetTickCount64() - start));
}
void Scene_Rock(int x, int z, std::vector<RockTriangle>& out) {
  out.clear();
  const auto cell = g_cells.find(Key(x, z));
  if (cell == g_cells.end()) return;
  PrepareRock();
  static std::vector<RockPoint> points;
  static std::vector<int> edges;
  for (zCPolygon* p : cell->second) {
    if (!ShapedRock(p)) continue;
    const int count = p->polyNumVert;
    points.assign(count, {});
    edges.assign(count, 0);
    float middle = 0;
    for (int i = 0; i < count; i++) middle += p->vertex[i]->position[1] / count;
    for (int i = 0; i < count; i++) {
      const zVEC3& at = p->vertex[i]->position, & next = p->vertex[(i + 1) % count]->position;
      const RockEdge& e = g_rockEdges[Between(Spot(at), Spot(next))];
      // the foot of a wall: there is ground, and the wall goes up from it
      edges[i] = e.ground && (at[1] + next[1]) / 2 < middle - 10 ? 2 : e.rock > 1 ? 0 : 1;
    }
    for (int i = 0; i < count; i++) {
      RockPoint& r = points[i];
      const zVEC3& at = p->vertex[i]->position;
      const RockVertex& v = g_rockVertices[Spot(at)];
      const float l = sqrtf(v.n[0] * v.n[0] + v.n[1] * v.n[1] + v.n[2] * v.n[2]);
      for (int c = 0; c < 3; c++) { r.at[c] = at[c]; r.turned[c] = l > 1 ? v.n[c] / l : p->polyPlane.normal[c]; }
      r.u = p->feature[i]->texu; r.v = p->feature[i]->texv; r.light = p->feature[i]->lightStat.r / 255.0f;
      const int a = edges[i], b = edges[(i + count - 1) % count];
      r.rim = a == 1 || b == 1 ? 1 : a == 2 || b == 2 ? 2 : 0;
    }
    for (int i = 2; i < count; i++) {
      RockTriangle t{};
      t.p[0] = points[0]; t.p[1] = points[i - 1]; t.p[2] = points[i];
      t.edge[0] = i == 2 ? edges[0] : 0; t.edge[1] = edges[i - 1]; t.edge[2] = i == count - 1 ? edges[count - 1] : 0;
      t.picture = p->material->texture;
      out.push_back(t);
    }
  }
}

int Scene_Items(const float eye[3], float out[16][4]) {
  if (!ogame || !ogame->GetGameWorld() || !ogame->GetGameWorld()->voblist_items) return 0;
  struct Item { float way, x, y, z; };
  static std::vector<Item> all;
  static int found = 0;
  static float last[16][4] = {};
  static ULONGLONG looked = 0;
  const ULONGLONG time = GetTickCount64();
  // there are thousands of them, and they hardly ever move
  if (time - looked > 250) {
    looked = time;
    all.clear();
    int guard = 0;
    for (auto* l = ogame->GetGameWorld()->voblist_items->GetNextInList(); l && guard < 20000; l = l->GetNextInList(), guard++) {
      oCItem* i = l->GetData();
      if (!i || !i->homeWorld) continue;
      const float x = i->trafoObjToWorld[0][3], z = i->trafoObjToWorld[2][3], dx = x - eye[0], dz = z - eye[2], way = dx * dx + dz * dz;
      if (way < 1800.0f * 1800.0f) all.push_back({ way, x, i->trafoObjToWorld[1][3], z });
    }
    std::sort(all.begin(), all.end(), [](const Item& a, const Item& b) { return a.way < b.way; });
    found = std::min((int)all.size(), 16);
    memset(last, 0, sizeof(last));
    for (int i = 0; i < found; i++) { last[i][0] = all[i].x; last[i][1] = all[i].y; last[i][2] = all[i].z; last[i][3] = 62; }
  }
  memcpy(out, last, sizeof(last));
  return found;
}

int Scene_Feet(const float eye[3], float out[8][4], float speed[8]) {
  if (!ogame || !ogame->GetGameWorld() || !ogame->GetGameWorld()->voblist_npcs) return 0;
  struct Foot { float way, x, y, z, wide; const void* who; };
  static std::vector<Foot> all;
  all.clear();
  int guard = 0;
  for (auto* l = ogame->GetGameWorld()->voblist_npcs->GetNextInList(); l && guard < 4000; l = l->GetNextInList(), guard++) {
    oCNpc* n = l->GetData();
    if (!n || !n->homeWorld) continue;
    const zTBBox3D& b = n->bbox3D;
    const float x = (b.mins[0] + b.maxs[0]) / 2, z = (b.mins[2] + b.maxs[2]) / 2, dx = x - eye[0], dz = z - eye[2], way = dx * dx + dz * dz;
    if (way < 2200.0f * 2200.0f) all.push_back({ way, x, b.mins[1], z, std::clamp(std::max(b.maxs[0] - b.mins[0], b.maxs[2] - b.mins[2]) * 0.55f, 40.0f, 170.0f), n });
  }
  std::sort(all.begin(), all.end(), [](const Foot& a, const Foot& b) { return a.way < b.way; });
  const int count = std::min((int)all.size(), 8);
  for (int i = 0; i < count; i++) { out[i][0] = all[i].x; out[i][1] = all[i].y; out[i][2] = all[i].z; out[i][3] = all[i].wide; }
  // where they were a moment ago
  struct Trace { float x = 0, z = 0, speed = 0; ULONGLONG time = 0; };
  static std::unordered_map<const void*, Trace> traces;
  const ULONGLONG time = GetTickCount64();
  if (traces.size() > 200) traces.clear();
  for (int i = 0; i < count; i++) {
    Trace& t = traces[all[i].who];
    const float passed = (time - t.time) / 1000.0f;
    if (passed > 0.03f) {
      const float way = sqrtf((all[i].x - t.x) * (all[i].x - t.x) + (all[i].z - t.z) * (all[i].z - t.z)), now = passed < 0.5f ? std::min(way / passed / 420, 1.0f) : 0;
      t.speed += (now - t.speed) * std::min(passed * 5, 1.0f);
      t.x = all[i].x; t.z = all[i].z; t.time = time;
    }
    speed[i] = t.speed;
  }
  return count;
}

void Scene_Light(float dark[3], float bright[3]) {
  for (int i = 0; i < 3; i++) { dark[i] = 0.1f; bright[i] = 0.6f; }
  zCWorld* world = ogame ? ogame->GetGameWorld() : nullptr;
  auto* sky = world && world->activeSkyControler ? zDYNAMIC_CAST<zCSkyControler_Outdoor>(world->activeSkyControler) : nullptr;
  if (!sky) return;
  const zCOLOR& a = sky->polyLightCLUT[0], & b = sky->polyLightCLUT[255];
  dark[0] = a.r / 255.0f; dark[1] = a.g / 255.0f; dark[2] = a.b / 255.0f;
  bright[0] = b.r / 255.0f; bright[1] = b.g / 255.0f; bright[2] = b.b / 255.0f;
}

void Scene_Standing(int x, int z, std::vector<Standing>& out) {
  out.clear();
  if (!ogame || !ogame->GetGameWorld() || !ogame->GetGameWorld()->bspTree.bspRoot) return;
  static zCArray<zCVob*> found;
  found.EmptyList();
  zTBBox3D box;
  box.mins = zVEC3(x * kCell, -1e6f, z * kCell);
  box.maxs = zVEC3((x + 1) * kCell, 1e6f, (z + 1) * kCell);
  ogame->GetGameWorld()->bspTree.bspRoot->CollectVobsInBBox3D(found, box);
  for (int i = 0; i < found.GetNum(); i++) {
    zCVob* v = found[i];
    if (!v || !v->visual || !v->showVisual || v->type == zVOB_TYPE_ITEM || v->type == zVOB_TYPE_NSC || v->visualCamAlign != 0) continue;
    const zTBBox3D& b = v->bbox3D;
    // trees, houses and fences are too large for a box
    if (b.maxs[0] - b.mins[0] > 300 || b.maxs[2] - b.mins[2] > 300) continue;
    if (auto* mesh = zDYNAMIC_CAST<zCProgMeshProto>(v->visual)) {
      bool leaves = false;
      for (int s = 0; s < mesh->numSubMeshes; s++) leaves |= HasHoles(mesh->subMeshList[s].material);
      if (leaves) continue;
    }
    else if (!zDYNAMIC_CAST<zCModel>(v->visual)) continue;
    out.push_back({ { b.mins[0], b.mins[1], b.mins[2] }, { b.maxs[0], b.maxs[1], b.maxs[2] } });
  }
}

void Scene_Forest(int x, int z, std::vector<ForestSpot>& out) {
  out.clear();
  std::vector<GrassGround> ground;
  Scene_Grass(x, z, ground);
  if (ground.empty() || !ogame || !ogame->GetGameWorld() || !ogame->GetGameWorld()->bspTree.bspRoot) return;
  // trees: high things with leaves, and leaves that belong to the world itself
  const float kNear = 1300;
  struct Leaves { float x, y, z, much; };
  std::vector<Leaves> trees;
  static zCArray<zCVob*> found;
  found.EmptyList();
  const zVEC3 low(x * kCell - kNear, -1e6f, z * kCell - kNear), high((x + 1) * kCell + kNear, 1e6f, (z + 1) * kCell + kNear);
  zTBBox3D box;
  for (int i = 0; i < 3; i++) { box.mins[i] = low[i]; box.maxs[i] = high[i]; }
  ogame->GetGameWorld()->bspTree.bspRoot->CollectVobsInBBox3D(found, box);
  for (int i = 0; i < found.GetNum(); i++) {
    zCVob* v = found[i];
    if (!v || !v->visual || v->type == zVOB_TYPE_ITEM || v->type == zVOB_TYPE_NSC || v->bbox3D.maxs[1] - v->bbox3D.mins[1] < 450) continue;
    auto* mesh = zDYNAMIC_CAST<zCProgMeshProto>(v->visual);
    if (!mesh) continue;
    bool leaves = false;
    for (int s = 0; s < mesh->numSubMeshes; s++) leaves |= HasHoles(mesh->subMeshList[s].material);
    if (leaves) trees.push_back({ (v->bbox3D.mins[0] + v->bbox3D.maxs[0]) / 2, v->bbox3D.maxs[1], (v->bbox3D.mins[2] + v->bbox3D.maxs[2]) / 2, 1 });
  }
  for (int i = x - 1; i <= x + 1; i++) for (int j = z - 1; j <= z + 1; j++) {
    const auto cell = g_cells.find(Key(i, j));
    if (cell == g_cells.end()) continue;
    for (zCPolygon* p : cell->second) if (HasHoles(p->material)) {
      const zVEC3& at = p->vertex[0]->position;
      if (at[0] > low[0] && at[0] < high[0] && at[2] > low[2] && at[2] < high[2]) trees.push_back({ at[0], at[1], at[2], 0.1f });
    }
  }
  unsigned n = (unsigned)(x * 7919 + z * 104729) | 1;
  auto chance = [&] { n = n * 1664525u + 1013904223u; return (n >> 8) / 16777216.0f; };
  float rest = 0;
  for (const GrassGround& g : ground) {
    const float a[3] = { g.p[1][0] - g.p[0][0], g.p[1][1] - g.p[0][1], g.p[1][2] - g.p[0][2] }, b[3] = { g.p[2][0] - g.p[0][0], g.p[2][1] - g.p[0][1], g.p[2][2] - g.p[0][2] };
    const float c[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
    // one for nine square meters
    const float wanted = 0.5f * sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]) / 90000 + rest;
    const int count = (int)wanted;
    rest = wanted - count;
    for (int i = 0; i < count && out.size() < 250; i++) {
      float s = chance(), t = chance();
      if (s + t > 1) { s = 1 - s; t = 1 - t; }
      const ForestSpot at{ g.p[0][0] + a[0] * s + b[0] * t, g.p[0][1] + a[1] * s + b[1] * t, g.p[0][2] + a[2] * s + b[2] * t };
      if (at.y < Scene_Sea() + 250) continue;
      float around = 0;
      for (const Leaves& l : trees) {
        const float dx = l.x - at.x, dz = l.z - at.z;
        if (l.y > at.y + 300 && l.y < at.y + 4000 && dx * dx + dz * dz < kNear * kNear) around += l.much;
      }
      if (around >= 2.5f) out.push_back(at);
    }
  }
}

void Scene_Things(const float center[3], float range, std::vector<SceneThing>& out) {
  out.clear();
  if (!ogame || !ogame->GetGameWorld() || !ogame->GetGameWorld()->bspTree.bspRoot) return;
  zTBBox3D box;
  for (int i = 0; i < 3; i++) { box.mins[i] = center[i] - range; box.maxs[i] = center[i] + range; }
  static zCArray<zCVob*> found;
  found.EmptyList();
  ogame->GetGameWorld()->bspTree.bspRoot->CollectVobsInBBox3D(found, box);
  for (int i = 0; i < found.GetNum(); i++) {
    zCVob* v = found[i];
    if (!v || !v->visual || !v->showVisual || v->type == zVOB_TYPE_ITEM || v->type == zVOB_TYPE_NSC || v->visualCamAlign != 0 || (v->visualAlphaEnabled && v->visualAlpha < 0.6f)) continue;
    auto* mesh = zDYNAMIC_CAST<zCProgMeshProto>(v->visual);
    if (!mesh || mesh->numSubMeshes <= 0) continue;
    const zTBBox3D& b = v->bbox3D;
    // small ones are not worth it
    if (std::max({ b.maxs[0] - b.mins[0], b.maxs[1] - b.mins[1], b.maxs[2] - b.mins[2] }) < 35) continue;
    SceneThing t{ mesh, {}, mesh->posList.numInArray, mesh->numSubMeshes };
    for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) t.place[r][c] = v->trafoObjToWorld[r][c];
    out.push_back(t);
  }
}

void Scene_Mesh(const void* mesh, std::vector<ScenePoint>& out) {
  out.clear();
  auto* m = (zCProgMeshProto*)mesh;
  for (int s = 0; s < m->numSubMeshes; s++) {
    auto& sub = m->subMeshList[s];
    const float leaf = HasHoles(sub.material) ? 1.0f : 0.0f;
    for (int t = 0; t < sub.triList.numInArray; t++) {
      for (int k = 0; k < 3; k++) {
        const int w = sub.triList.array[t].wedge[k];
        if (w >= sub.wedgeList.numInArray) continue;
        const auto& wedge = sub.wedgeList.array[w];
        const zVEC3& at = m->posList.array[wedge.position];
        out.push_back({ at[0], at[1], at[2], wedge.texUV[0], wedge.texUV[1], leaf });
      }
    }
  }
}

} // namespace ENGINE
