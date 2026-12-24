#include <Windows.h>
#include <ZenGin/zGothicAPI.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include "Scene.h"
#include "Visuals.h"

namespace Gothic_II_Addon {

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
static float Dense(zCMaterial* m) {
  static std::unordered_map<zCTexture*, float> known;
  static unsigned world = 0;
  if (world != Scene_World()) { world = Scene_World(); known.clear(); }
  zCTexture* texture = m ? m->texture : nullptr;
  if (!texture || texture->hasAlpha) return 0;
  const auto it = known.find(texture);
  if (it != known.end()) return it->second;
  const zSTRING name = texture->GetObjectName();
  const char* text = name.ToChar();
  float dense = 0;
  if (text) {
    if (strstr(text, "GRASS") || strstr(text, "WIESE") || strstr(text, "MEADOW")) dense = strstr(text, "STONE") ? 0.6f : 1.0f;
    else if (strstr(text, "WALDBODEN") || strstr(text, "WBODEN") || strstr(text, "FORESTGROUND") || strstr(text, "DARKWOOD_BODEN") || strstr(text, "MOSS")) dense = 0.5f;
    if (strstr(text, "TRANS")) dense *= 0.5f;
    if (strstr(text, "ROOF") || strstr(text, "WALL") || strstr(text, "PATH")) dense = 0;
  }
  known[texture] = dense;
  return dense;
}
void Scene_Grass(int x, int z, std::vector<GrassGround>& out) {
  out.clear();
  const auto cell = g_cells.find(Key(x, z));
  if (cell == g_cells.end()) return;
  for (zCPolygon* p : cell->second) {
    const float dense = fabsf(p->polyPlane.normal[1]) > 0.72f && !p->flags.sectorPoly ? Dense(p->material) : 0;
    if (dense <= 0) continue;
    for (int i = 2; i < p->polyNumVert; i++) {
      GrassGround g{ {}, dense };
      int n = 0;
      for (int k : { 0, i - 1, i }) { for (int c = 0; c < 3; c++) g.p[n][c] = p->vertex[k]->position[c]; n++; }
      out.push_back(g);
    }
  }
}

float Scene_Green(float x, float z) {
  static std::unordered_map<unsigned, float> known;
  static unsigned world = 0;
  if (world != Scene_World()) { world = Scene_World(); known.clear(); }
  if (!world) return 0;
  const int cx = (int)floorf(x / kCell), cz = (int)floorf(z / kCell);
  const auto it = known.find(Key(cx, cz));
  if (it != known.end()) return it->second;
  double area = 0;
  for (int i = cx - 1; i <= cx + 1; i++) for (int j = cz - 1; j <= cz + 1; j++) {
    const auto cell = g_cells.find(Key(i, j));
    if (cell != g_cells.end()) for (zCPolygon* p : cell->second) if (fabsf(p->polyPlane.normal[1]) > 0.6f) area += Dense(p->material) * p->GetArea();
  }
  return known[Key(cx, cz)] = (float)std::min(area / (kCell * kCell * 2), 1.0);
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
    SceneThing t{ mesh, {} };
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

} // namespace Gothic_II_Addon
