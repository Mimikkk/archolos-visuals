#pragma once
#include "Engine.h"

#include <string>

// Windows.h defines them as macros
#undef min
#undef max

namespace ENGINE {
  class zCCamera;

  // Gothic.ini, section [VISUALS]. 1 = as intended
  struct Settings {
    bool on = true;
    float night = 1;
    // the shader over the picture
    bool shader = true;
    float shadows = 1, clarity = 1, sharpness = 1, colors = 1, glow = 1;
    // the last two need a depth map
    float edges = 1, corners = 1, sky = 1, rays = 1, air = 1, lamps = 1, bounce = 1;
    float water = 1, wet = 1, mist = 1, talk = 1, wind = 1, clouds = 1, relief = 1, gloss = 1, sunShadows = 1, grass = 1, inside = 1, glowAir = 1, sparks = 1, dust = 1, fireflies = 1, haze = 1, fireShadows = 1, daylight = 1, beams = 1, steady = 1, detail = 1, litter = 1, rocks = 1;
  };
  extern Settings g_set;
  // Light.cpp: 0 = day or under a roof, 1 = the middle of the night outdoors, times the strength
  float NightNow();
  struct Sun { float x, y, rays, shape; float color[3], air; float way[3]; float night; };
  // the lights around the camera: strength, 12 places with range, 12 colors
  struct Lamps {
    float light[4], place[12][4], color[12][4];
    // where the flame really is: the game puts its lights in front of torches. The last one: size of the flame, 0 = nothing burns there, below 0 = magic
    float source[12][4];
    // sparks of a lamp are always the same cards, whatever its place in the list is
    int slot[12];
    // the same lamps, standing where their flames are. sparks: only those with a flame count
    Lamps AtSource(bool sparks) const {
      Lamps l = *this;
      for (int i = 0; i < 12; i++) {
        for (int j = 0; j < 3; j++) l.place[i][j] = source[i][j];
        if (!sparks) continue;
        l.place[i][3] = source[i][3];
      }
      if (!sparks) return l;
      const Lamps mine = l;
      for (int i = 0; i < 12; i++) l.color[i][3] = 0;
      for (int i = 0; i < (int)light[2]; i++) if (source[i][3] != 0) for (int j = 0; j < 4; j++) { l.place[slot[i]][j] = mine.place[i][j]; l.color[slot[i]][j] = mine.color[i][j]; }
      l.light[2] = 12;
      return l;
    }
  };
  Lamps LampsNow(zCCamera& camera);
  // camera to world with the place of the camera, color of the sky and seconds, mist / wet ground / distance of a talk / height of the
  // player's feet, strength of the water. The same order as in the shader, from register 33 on
  // Then: strength of the clouds, rain, how far the wind has moved them, light of the sun or moon.
  // Then: lightning, shadows of the clouds, rings of raindrops, 1 = outdoors
  struct Place { float world[3][4], above[4], weather[4], sea[4], clouds[4], rain[4]; };
  Place PlaceNow(zCCamera& camera);
  // 0 = the player is under a roof, 1 = outdoors
  float SunOpen();
  // the direction to the sun in the world, for tests
  extern float g_sunWay[3];
  Sun SunNow(zCCamera& camera, float halfWidth, float halfHeight);

  void Log(const char* format, ...);

  // Post.cpp: change the picture that has been drawn so far
  struct View { float nearest, farthest, halfWidth, halfHeight; };
  // compiles the shaders in another thread
  void Post_Start();
  // before water and everything else that can be seen through
  void Post_Early(const View& view, const Sun& sun, const Lamps& lamps, const Place& place);
  // the shader draws clouds: the game can leave its own away
  bool Post_HasClouds();
  // while the drops of the rain are drawn
  void Post_Rain(bool on);
  // walls, ground and things get a relief while this is on. depth = how deep, in cm. 0 = off
  void Post_Relief(float depth, float gloss, float wet);
  // where the camera is, for what follows
  void Post_World(const Place& place);
  // what the next things are made of: 0 stone, 1 soil, 2 wood, 3 plaster and cloth, -1 nothing. world: polygons of the world
  // the color of the fog as it is drawn
  void PaleFog(float color[3]);
  // the picture (zCTexture) of the polygons that are drawn next
  // turned: what is dark stands out
  // covered: Rock.cpp draws something in front of them
  void Post_Picture(const void* picture, bool covered, bool turned);
  bool Post_HasRock();
  bool Falls_Any();
  // The plant that is drawn next. at: its root in the world and its height, 0 = leaves of the world itself. how far its leaves move, tree or
  // not, 1 = light shines through. nullptr = no plant
  void Post_Plant(const float at[4], float much, bool tree);
  bool Post_OwnWind();
  void Post_Detail(int kind, bool world);
  // the next thing is a tree: middle of its crown seen from the camera, radius, a number of its own, 3 x nothing. nullptr = no tree
  void Post_Crown(const float* crown);
  // while a person is drawn: once more, seen from the sun
  void Post_Person(bool on, const Place* place);
  // the light for it, seen from the camera: direction to the sun with its strength, place of the nearest lamp with its range
  void Post_ReliefLight(const float sun[4], const float lamp[4], const float up[4]);
  // heights of the sea and of the nearest lake: the land above them is wet
  void Post_Shore(float sea, float lake);
  // a picture of the world begins
  void Post_Begin();
  // the world has been drawn, or not: from here on nothing is moved for the smoothing any more
  void Post_End();
  // around a small world with a camera of its own that is drawn inside of the picture
  void Post_Aside(bool begin);
  // while water is drawn: it leaves its distance in the depth map. False = there is no depth map, draw as usual
  bool Post_WaterBegin(const View& view);
  void Post_WaterEnd(const View& view, const Sun& sun, const Place& place);
  // when the whole world has been drawn
  void Post_Late(const View& view, const Sun& sun, const Place& place);
  // for tests: writes the picture as it is now to a file (.bmp)
  // for tests (ZVISUALS_TIMES): says when a part of the work takes long
  struct Watch {
    const char* const name;
    LARGE_INTEGER begin;
    Watch(const char* n) : name(n) { begin.QuadPart = 0; if (On()) QueryPerformanceCounter(&begin); }
    ~Watch() {
      if (!begin.QuadPart) return;
      LARGE_INTEGER now, second;
      QueryPerformanceCounter(&now);
      QueryPerformanceFrequency(&second);
      const float ms = (now.QuadPart - begin.QuadPart) * 1000.0f / second.QuadPart;
      if (ms > 3) Log("SLOW %s %.1f ms", name, ms);
    }
    static bool On() { static const bool on = GetEnvironmentVariableA("ZVISUALS_TIMES", nullptr, 0) > 0; return on; }
  };
  void Post_Save(const char* path, bool quarter = false);
  // the shader as text, or the file that replaces it
  std::string ShaderSource();

  // Post11.cpp: the same for GD3D11
  bool Post11_Find();
  void Post11_Late();
}
