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

// The polygons are in the leaves of the tree of the world. A polygon can be in several of them. The nodes above have coarser ones for the
// distance, which are left out
unsigned Scene_World() {
  static zCBspLeaf* known = nullptr;
  static int count = 0;
  static unsigned number = 0;
  zCBspTree* tree = ogame && ogame->GetGameWorld() ? &ogame->GetGameWorld()->bspTree : nullptr;
  if (!tree || !tree->bspRoot || !tree->leafList || tree->numLeafs <= 0) { known = nullptr; g_cells.clear(); return 0; }
  if (tree->leafList == known && tree->numPolys == count) return number;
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
  for (zCPolygon* p : all) {
    if (p->polyNumVert < 3 || !p->vertex || p->flags.portalPoly || p->flags.ghostOccluder || !CastsShadow(p->material)) continue;
    const zVEC3& at = p->vertex[0]->position;
    g_cells[Key((int)floorf(at[0] / kCell), (int)floorf(at[2] / kCell))].push_back(p);
  }
  Log("world: %u polygons in %u cells, %u ms", (unsigned)all.size(), (unsigned)g_cells.size(), (unsigned)(GetTickCount64() - start));
  return number;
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
