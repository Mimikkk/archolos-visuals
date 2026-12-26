#pragma once
#include "Engine.h"
// The world as plain triangles, for things that the renderer of the game cannot do: shadows and grass. Scene.cpp reads the game,
// Shadow.cpp draws, and neither knows the headers of the other

#include <vector>

namespace ENGINE {
  // leaf: 1 = the texture has holes
  struct ScenePoint { float x, y, z, u, v, leaf; };
  // a thing that stands in the world: its mesh and where it is (three rows, world = row * (x, y, z, 1))
  // points, parts: to recognise a mesh, because the game uses addresses again
  struct SceneThing { const void* mesh; float place[3][4]; int points, parts; };

  // cells of the world are squares of this many cm
  const float kCell = 3000;
  // changes with every world. 0 = none
  unsigned Scene_World();
  // height of the sea: where most of the water is
  float Scene_Sea();
  // for tests: the nearest place where land goes below the sea, and the direction to the water
  bool Scene_Shore(const float near_[3], float at[3], float out[2]);
  // the triangles of one cell. Three points each
  void Scene_Cell(int x, int z, std::vector<ScenePoint>& out);
  // ground where grass grows, one triangle. dense: 1 = a meadow
  struct GrassGround { float p[3][3]; float dense; };
  void Scene_Grass(int x, int z, std::vector<GrassGround>& out);
  // places on the ground of a forest, for fireflies: grass or moss with trees around, not a beach
  struct ForestSpot { float x, y, z; };
  void Scene_Forest(int x, int z, std::vector<ForestSpot>& out);
  void Scene_Things(const float center[3], float range, std::vector<SceneThing>& out);
  void Scene_Mesh(const void* mesh, std::vector<ScenePoint>& out);
}
