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
  // the answer that Scene_World gave last, at the beginning of this picture. For what is asked for each polygon: looking takes a while
  unsigned Scene_Known();
  // height of the sea: where most of the water is
  float Scene_Sea();
  // for tests: the nearest place where land goes below the sea, and the direction to the water
  bool Scene_Shore(const float near_[3], float at[3], float out[2]);
  // the triangles of one cell. Three points each
  void Scene_Cell(int x, int z, std::vector<ScenePoint>& out);
  // ground where grass grows, one triangle. dense: 1 = a meadow
  // light: how much light the world has put on each corner, 0 to 1. color: of its picture, 0 to 1
  struct GrassGround { float p[3][3]; float dense; bool forest; float light[3], color[3]; };
  void Scene_Grass(int x, int z, std::vector<GrassGround>& out);
  // ground where stones and leaves lie. stones: 1 = gravel, leaves: 1 = the floor of a forest
  struct LitterGround { float p[3][3]; float stones, leaves, light[3], color[3]; };
  void Scene_Litter(int x, int z, std::vector<LitterGround>& out);
  // Rock, one triangle. turned: direction, the same for all triangles that meet in a point. rim, edge: 0 = more rock, 1 = something else, 2 = the ground
  struct RockPoint { float at[3], u, v, turned[3], light; int rim; };
  struct RockTriangle { RockPoint p[3]; int edge[3]; const void* picture; int kind; };
  // what gets a shape: rock, walls of stone, dark beams with pale plaster between them, roofs, planks
  enum { SHAPE_NONE, SHAPE_ROCK, SHAPE_STONE, SHAPE_BEAMS, SHAPE_ROOF, SHAPE_PLANKS };
  // A square of the world and those around it, copied, so that another thread can work on it while the game does what it wants
  struct RockSource {
    struct Polygon { const void* picture; int first, count; float n[3], area; int kind; bool water, fall, mine; };
    std::vector<Polygon> polygons;
    std::vector<RockPoint> points;
    // so many of the polygons, the first ones, belong to the square itself
    int own = 0;
  };
  // where a rock comes out of the ground, or its upper edge (top): a place every 25 cm, the direction out of the rock, the light there
  struct RockFoot { float at[3], out[2], light; bool top; };
  // false: there is no rock
  // falls: triangles of water that falls. Place, how far below the edge, how far above the foot
  bool Scene_CopyRock(int x, int z, RockSource& out);
  // rock as triangles, and places on what it must not grow into: water, bridges, houses. Three numbers each
  void Scene_Rock(const RockSource& from, std::vector<RockTriangle>& out, std::vector<float>& obstacles, std::vector<float>& water, std::vector<RockFoot>& feet, std::vector<float>& falls);
  // is this polygon (zCPolygon) drawn once more with a shape
  int Scene_Shape(void* polygon);
  // is this water that falls
  bool Scene_IsFall(void* polygon);
  // who treads on it: the nearest people and animals, place and radius. Returns how many
  // speed: 0 = stands, 1 = runs
  int Scene_Feet(const float eye[3], float out[8][4], float speed[8]);
  // things that lie on the ground near the camera: grass must not hide them
  int Scene_Items(const float eye[3], float out[16][4]);
  // the light outdoors at this hour, for places with no and with all of it
  void Scene_Light(float dark[3], float bright[3]);
  // places on the ground of a forest, for fireflies: grass or moss with trees around, not a beach
  struct ForestSpot { float x, y, z; };
  // things that stand in a square: grass must not grow through them. low, high = their box
  struct Standing { float low[3], high[3]; };
  void Scene_Standing(int x, int z, std::vector<Standing>& out);
  void Scene_Forest(int x, int z, std::vector<ForestSpot>& out);
  void Scene_Things(const float center[3], float range, std::vector<SceneThing>& out);
  void Scene_Mesh(const void* mesh, std::vector<ScenePoint>& out);
}
