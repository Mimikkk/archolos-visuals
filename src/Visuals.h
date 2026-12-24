#pragma once

#include <string>

// Windows.h defines them as macros
#undef min
#undef max

namespace Gothic_II_Addon {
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
  };
  extern Settings g_set;
  // Light.cpp: 0 = day or under a roof, 1 = the middle of the night outdoors, times the strength
  float NightNow();
  struct Sun { float x, y, rays, shape; float color[3], air; float way[3], unused; };
  // the lights around the camera: strength, 12 places with range, 12 colors
  struct Lamps { float light[4], place[12][4], color[12][4]; };
  Lamps LampsNow(zCCamera& camera);
  // the direction to the sun in the world, for tests
  extern float g_sunWay[3];
  Sun SunNow(zCCamera& camera, float halfWidth, float halfHeight);

  void Log(const char* format, ...);

  // Post.cpp: change the picture that has been drawn so far
  struct View { float nearest, farthest, halfWidth, halfHeight; };
  // compiles the shaders in another thread
  void Post_Start();
  // before water and everything else that can be seen through
  void Post_Early(const View& view, const Sun& sun, const Lamps& lamps);
  // when the whole world has been drawn
  void Post_Late(const View& view, const Sun& sun);
  // for tests: writes the picture as it is now to a file (.bmp)
  void Post_Save(const char* path);
  // the shader as text, or the file that replaces it
  std::string ShaderSource();

  // Post11.cpp: the same for GD3D11
  bool Post11_Find();
  void Post11_Late();
}
