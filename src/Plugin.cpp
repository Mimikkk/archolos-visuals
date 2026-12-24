// zVisuals - a clearer and nicer picture for The Chronicles of Myrtana: Archolos.
//
//   Light.cpp   nights with moonlight
//   Post.cpp    a shader over the world, before the interface is drawn
//
// F8 switches everything off and on, to compare.

#include <Windows.h>
#include <Union/Hook.h>
#include <ZenGin/zGothicAPI.h>
#include <algorithm>
#include <intrin.h>
#include <cmath>
#include <cstdio>
#include <string>
#include "Visuals.h"

#define ZV_VERSION "0.2.0"

namespace Gothic_II_Addon {

Settings g_set;
static Settings g_wanted;

void Log(const char* format, ...) {
  static std::string path = [] {
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::string s = exe;
    s = s.substr(0, s.find_last_of("/\\") + 1) + "zVisuals.log";
    // one file for each start of the game
    DeleteFileA(s.c_str());
    return s;
  }();
  FILE* f = fopen(path.c_str(), "ab");
  if (!f) return;
  SYSTEMTIME t;
  GetLocalTime(&t);
  fprintf(f, "%02d:%02d:%02d  ", t.wHour, t.wMinute, t.wSecond);
  va_list a;
  va_start(a, format);
  vfprintf(f, format, a);
  va_end(a);
  fputs("\r\n", f);
  fclose(f);
}

// Missing entries are added by the game
static void ReadSettings() {
  static bool done = false;
  if (done || !zoptions) return;
  done = true;
  const zSTRING section("VISUALS");
  auto percent = [&](const char* key) { return std::clamp(zoptions->ReadInt(section, key, 100), 0, 200) / 100.0f; };
  g_wanted.on = zoptions->ReadInt(section, "Enabled", 1) != 0;
  g_wanted.night = percent("NightLight");
  g_wanted.shader = zoptions->ReadInt(section, "Shader", 1) != 0;
  g_wanted.shadows = percent("Shadows");
  g_wanted.clarity = percent("Clarity");
  g_wanted.sharpness = percent("Sharpness");
  g_wanted.colors = percent("Colors");
  g_wanted.glow = percent("Glow");
  g_wanted.edges = percent("SmoothEdges");
  g_wanted.corners = percent("AmbientOcclusion");
  g_wanted.sky = percent("SoftSky");
  g_wanted.rays = percent("SunRays");
  g_wanted.air = percent("SunnyAir");
  g_wanted.lamps = percent("LampLight");
  g_wanted.bounce = percent("ReflectedLight");
  Log("zVisuals " ZV_VERSION ": %s, night %.0f, shader %d (shadows %.0f, clarity %.0f, sharpness %.0f, colors %.0f, glow %.0f, edges %.0f, corners %.0f, sky %.0f, rays %.0f, air %.0f, lamps %.0f, reflected %.0f)", g_wanted.on ? "on" : "off", g_wanted.night * 100, g_wanted.shader,
      g_wanted.shadows * 100, g_wanted.clarity * 100, g_wanted.sharpness * 100, g_wanted.colors * 100, g_wanted.glow * 100, g_wanted.edges * 100, g_wanted.corners * 100, g_wanted.sky * 100, g_wanted.rays * 100, g_wanted.air * 100, g_wanted.lamps * 100, g_wanted.bounce * 100);
}
static void Use(bool on) {
  g_set = g_wanted;
  g_set.on = on;
  if (!on) { g_set.night = 0; g_set.shader = false; }
}

// ================================================================ for tests: ZVISUALS_TEST=<hour> sets the time and changes between off and on
static int g_testFrame = 0;
static int TestHour() {
  static const int hour = [] {
    char v[8] = {};
    return GetEnvironmentVariableA("ZVISUALS_TEST", v, sizeof(v)) > 0 ? atoi(v) : -1;
  }();
  return hour;
}

void __fastcall Render_h(void*, void*);
static auto Hook_Render = Union::CreateHook((void*)0x006C86A0, &Render_h, Union::HookType::Hook_Detours);
void __fastcall Render_h(void* self, void* edx) {
  ReadSettings();
  static bool on = g_wanted.on, held = false;
  const bool down = (GetAsyncKeyState(VK_F8) & 0x8000) && GetActiveWindow();
  if (down && !held) { on = !on; if (screen) screen->PrintTimedCX(600, zSTRING(on ? "zVisuals: on" : "zVisuals: off"), 1500, nullptr); }
  held = down;
  if (TestHour() >= 0 && ogame && ogame->GetWorldTimer()) {
    int& frames = g_testFrame;
    // setting the time is expensive: all people get their daily routine again
    int hour = 0, minute = 0;
    ogame->GetWorldTimer()->GetTime(hour, minute);
    if (hour != TestHour()) ogame->SetTime(ogame->GetWorldTimer()->GetDay(), TestHour(), 30);
    // look at the sun
    if (frames % 60 == 30 && oCNpc::player) {
      const zVEC3 at = oCNpc::player->GetPositionWorld();
      oCNpc::player->SetHeadingYWorld(zVEC3(at[0] + g_sunWay[0] * 1000, at[1], at[2] + g_sunWay[2] * 1000));
    }
    static ULONGLONG since = 0;
    if (frames % 150 == 0) {
      if (since) Log("TEST 150 pictures with zVisuals %s: %.1f ms each", on ? "on" : "off", (GetTickCount64() - since) / 150.0);
      since = GetTickCount64();
    }
    on = frames++ / 150 % 2 == 1;
  }
  Use(on);
  Hook_Render(self, edx);
}

// The world has been drawn, the interface has not
static zCCamera* g_camera = nullptr;
static View Eye() {
  float x = 90, y = 60;
  g_camera->GetFOV(x, y);
  return { g_camera->nearClipZ, g_camera->farClipZ, tanf(x * 0.00872665f), tanf(y * 0.00872665f) };
}
void __fastcall WorldRender_h(void*, void*, zCCamera&);
static auto Hook_WorldRender = Union::CreateHook((void*)0x00621700, &WorldRender_h, Union::HookType::Hook_Detours);
void __fastcall WorldRender_h(void* world, void* edx, zCCamera& camera) {
  // items in the inventory are drawn in small worlds of their own
  const bool ours = g_set.shader && ogame && world == ogame->GetGameWorld();
  if (ours) g_camera = &camera;
  Hook_WorldRender(world, edx, camera);
  if (TestHour() >= 0 && ogame && world == ogame->GetGameWorld()) SunNow(camera, 1, 1);
  if (ours) { g_camera = &camera; const View eye = Eye(); Post_Late(eye, SunNow(camera, eye.halfWidth, eye.halfHeight)); }
  // the last picture of each part of a test
  if (g_testFrame % 150 == 148 && ogame && world == ogame->GetGameWorld()) {
    char path[64];
    sprintf(path, "zVisuals-%02d-%s.bmp", g_testFrame / 300, g_set.on ? "on" : "off");
    Post_Save(path);
  }
  g_camera = nullptr;
}

// zCRnd_D3D::RenderAlphaSortList: water, smoke, glass. The sky calls it four times before anything of the world is there. The call that
// counts is the one at the end of zCWorld::Render
void __fastcall SeeThrough_h(void*, void*);
static auto Hook_SeeThrough = Union::CreateHook((void*)0x00650A60, &SeeThrough_h, Union::HookType::Hook_Detours);
void __fastcall SeeThrough_h(void* renderer, void* edx) {
  if (g_camera && (unsigned)_ReturnAddress() == 0x00621847) {
    const View eye = Eye();
    const Sun sun = SunNow(*g_camera, eye.halfWidth, eye.halfHeight);
    const Lamps lamps = LampsNow(*g_camera);
    Post_Early(eye, sun, lamps);
  }
  Hook_SeeThrough(renderer, edx);
}

} // namespace Gothic_II_Addon

BOOL WINAPI DllMain(HMODULE, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH && GetGameVersion() != Engine_G2A) return FALSE;
  if (reason == DLL_PROCESS_ATTACH) Gothic_II_Addon::Post_Start();
  return TRUE;
}
