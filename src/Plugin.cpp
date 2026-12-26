// zVisuals - a clearer and nicer picture for Gothic, Gothic II and The Chronicles of Myrtana: Archolos.
//
//   Light.cpp   nights with moonlight
//   Post.cpp    a shader over the world, before the interface is drawn
//
// F8 switches everything off and on, to compare.

#include <Windows.h>
#include <Union/Hook.h>
#include <ZenGin/zGothicAPI.h>
#include "Engine.h"
#include <algorithm>
#include <intrin.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>
#include "Visuals.h"
#include "Scene.h"

#define ZV_VERSION "0.10.1"

namespace ENGINE {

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
  // for tests: ZVISUALS_SET=Relief=0;Glow=50 without touching the settings of the player
  char over[256] = ";";
  GetEnvironmentVariableA("ZVISUALS_SET", over + 1, sizeof(over) - 1);
  auto percent = [&](const char* key) {
    const std::string name = std::string(";") + key + "=";
    if (const char* found = strstr(over, name.c_str())) return atoi(found + name.size()) / 100.0f;
    return std::clamp(zoptions->ReadInt(section, key, 100), 0, 200) / 100.0f;
  };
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
  g_wanted.water = percent("Water");
  g_wanted.wet = percent("WetGround");
  g_wanted.mist = percent("MorningMist");
  g_wanted.talk = percent("SoftTalks");
  g_wanted.wind = percent("Wind");
  g_wanted.clouds = percent("Clouds");
  g_wanted.relief = percent("Relief");
  g_wanted.gloss = percent("Gloss");
  g_wanted.sunShadows = percent("SunShadows");
  g_wanted.inside = percent("InsideLight");
  g_wanted.glowAir = percent("GlowingAir");
  g_wanted.sparks = percent("Sparks");
  g_wanted.dust = percent("Dust");
  g_wanted.fireflies = percent("Fireflies");
  g_wanted.haze = percent("HeatHaze");
  g_wanted.fireShadows = percent("FireShadows");
  g_wanted.daylight = percent("Exposure");
  g_wanted.beams = percent("SunBeams");
  g_wanted.steady = percent("SmoothOverTime");
  g_wanted.detail = percent("SurfaceDetail");
  g_wanted.litter = percent("GroundCover");
  g_wanted.rocks = percent("RockShape");
  g_wanted.grass = percent("Grass");
  Log("zVisuals " ZV_VERSION ": %s, night %.0f, shader %d (shadows %.0f, clarity %.0f, sharpness %.0f, colors %.0f, glow %.0f, edges %.0f, corners %.0f, sky %.0f, rays %.0f, air %.0f, lamps %.0f, reflected %.0f, water %.0f, wet %.0f, mist %.0f, talks %.0f, wind %.0f, clouds %.0f, relief %.0f, gloss %.0f, sun shadows %.0f, grass %.0f, inside %.0f, glowing air %.0f, sparks %.0f, dust %.0f, fireflies %.0f, haze %.0f, fire shadows %.0f, exposure %.0f, beams %.0f, over time %.0f, detail %.0f, ground cover %.0f)", g_wanted.on ? "on" : "off", g_wanted.night * 100, g_wanted.shader,
      g_wanted.shadows * 100, g_wanted.clarity * 100, g_wanted.sharpness * 100, g_wanted.colors * 100, g_wanted.glow * 100, g_wanted.edges * 100, g_wanted.corners * 100, g_wanted.sky * 100, g_wanted.rays * 100, g_wanted.air * 100, g_wanted.lamps * 100, g_wanted.bounce * 100,
      g_wanted.water * 100, g_wanted.wet * 100, g_wanted.mist * 100, g_wanted.talk * 100, g_wanted.wind * 100, g_wanted.clouds * 100, g_wanted.relief * 100, g_wanted.gloss * 100, g_wanted.sunShadows * 100, g_wanted.grass * 100, g_wanted.inside * 100, g_wanted.glowAir * 100, g_wanted.sparks * 100, g_wanted.dust * 100, g_wanted.fireflies * 100, g_wanted.haze * 100, g_wanted.fireShadows * 100, g_wanted.daylight * 100, g_wanted.beams * 100, g_wanted.steady * 100, g_wanted.detail * 100, g_wanted.litter * 100);
}
static void Use(bool on) {
  g_set = g_wanted;
  g_set.on = on;
  if (!on) { g_set.night = 0; g_set.shader = false; g_set.wind = 0; }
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

// ZVISUALS_FILM=0|1: all the time off or on, the camera pans slowly, no pictures are saved. Two films of the same places can be put side by side
static int Film() {
  static const int film = [] {
    char v[8] = {};
    return GetEnvironmentVariableA("ZVISUALS_FILM", v, sizeof(v)) > 0 ? atoi(v) : -1;
  }();
  return film;
}
// A camera of its own, the same in every film: behind the place where the player stands, turning slowly.
// ZVISUALS_LOOK=20,180 = where to look in each place, in degrees. Without it: once around
static void FilmCamera(zMAT4& m) {
  static std::vector<float> look = [] {
    char v[128] = {};
    GetEnvironmentVariableA("ZVISUALS_LOOK", v, sizeof(v) - 1);
    std::vector<float> all;
    for (char* p = strtok(v, ","); p; p = strtok(nullptr, ",")) all.push_back((float)atof(p));
    return all;
  }();
  static zVEC3 last(0, 0, 0), stand(0, 0, 0);
  static int frames = 0, place = -2;
  if (!oCNpc::player) return;
  const zVEC3 at = oCNpc::player->GetPositionWorld();
  const float x = at[0] - last[0], y = at[1] - last[1], z = at[2] - last[2];
  // the first place is where the save was made
  if (x * x + y * y + z * z > 1000.0f * 1000.0f) { frames = 0; place++; Log("TEST film: a new place"); }
  last = at;
  if (frames < 90) stand = at;
  const float part = std::clamp((frames++ - 120) / 490.0f, 0.0f, 1.0f);
  const float a = place >= 0 && place < (int)look.size() ? look[place] * 0.01745329f - 0.26f * cosf(part * 3.14159f) : part * 6.2831853f;
  const float s = sinf(a), c = cosf(a), down = 0.13f, cd = cosf(down), sd = sinf(down);
  const float right[3] = { c, 0, -s }, ahead[3] = { s * cd, -sd, c * cd }, up[3] = { s * sd, cd, c * sd };
  const float eye[3] = { stand[0] - s * 330, stand[1] + 95, stand[2] - c * 330 };
  for (int k = 0; k < 3; k++) { m[k][0] = right[k]; m[k][1] = up[k]; m[k][2] = ahead[k]; m[k][3] = eye[k]; }
}
static void OpenBag() {
#if defined(__G1)
  oCNpc::player->OpenInventory();
#else
  oCNpc::player->OpenInventory(0);
#endif
}
// ZVISUALS_CAM=yaw,pitch,yaw,pitch...: a camera that stands still, one view for each place (the first is where the save was made), in degrees.
// The player is behind it. Pictures of two versions show exactly the same
static std::vector<float> CamViews() {
  char v[256] = {};
  GetEnvironmentVariableA("ZVISUALS_CAM", v, sizeof(v) - 1);
  std::vector<float> all;
  for (char* p = strtok(v, ","); p; p = strtok(nullptr, ",")) all.push_back((float)atof(p));
  return all;
}
static bool StillCamera(zMAT4& m) {
  static const std::vector<float> views = CamViews();
  static zVEC3 last(0, 0, 0), stand(0, 0, 0);
  static int frames = 0, place = -1;
  if (views.size() < 2 || !oCNpc::player) return false;
  const zVEC3 at = oCNpc::player->GetPositionWorld();
  // ZVISUALS_TURN: another view for each picture, without going anywhere
  static const bool turn = GetEnvironmentVariableA("ZVISUALS_TURN", nullptr, 0) > 0;
  if (turn) place = g_testFrame / 300;
  if ((at - last).Length() > 1000) { frames = 0; if (!turn) place++; }
  last = at;
  // until the player has landed on the ground
  if (frames++ < 40) stand = at;
  // ZVISUALS_WALK: the camera goes on at the speed of a runner, a little above the ground
  static const bool walk = GetEnvironmentVariableA("ZVISUALS_WALK", nullptr, 0) > 0;
  static float way = 0;
  static LARGE_INTEGER before{};
  if (walk) {
    LARGE_INTEGER now, second;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&second);
    if (before.QuadPart && frames > 100) way += std::min((now.QuadPart - before.QuadPart) / (float)second.QuadPart, 0.1f) * 600;
    if (frames < 5) way = 0;
    before = now;
  }
  const size_t k = (size_t)std::max(place, 0) % (views.size() / 2) * 2;
  const float a = views[k] * 0.01745329f, down = views[k + 1] * 0.01745329f, s = sinf(a), c = cosf(a), cd = cosf(down), sd = sinf(down);
  const float right[3] = { c, 0, -s }, ahead[3] = { s * cd, -sd, c * cd }, up[3] = { s * sd, cd, c * sd }, eye[3] = { stand[0] + s * (70 + way), stand[1] + 95 + std::min(way, 300.0f), stand[2] + c * (70 + way) };
  for (int i = 0; i < 3; i++) { m[i][0] = right[i]; m[i][1] = up[i]; m[i][2] = ahead[i]; m[i][3] = eye[i]; }
  return true;
}
// ZVISUALS_TAKE=<pictures>: the player takes something every two seconds, and so many pictures are saved one by one
static int TestTake() {
  static const int count = [] {
    char v[8] = {};
    return GetEnvironmentVariableA("ZVISUALS_TAKE", v, sizeof(v)) > 0 ? atoi(v) : -1;
  }();
  return count;
}
static void TakeItem() {
#if !defined(__G1)
  oCNpc* p = oCNpc::player;
  if (!p || !p->homeWorld || g_testFrame < 300 || !parser) return;
  static oCItem* item = nullptr;
  const int part = g_testFrame % 120;
  auto key = [](WORD scan, bool down) { INPUT i{}; i.type = INPUT_KEYBOARD; i.ki.wScan = scan; i.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP); SendInput(1, &i, sizeof(i)); };
  if (part == 40) {
    const char* const names[] = { "ITMI_GOLD", "ITPO_HEALTH_01", "ITFO_APPLE" };
    const int index = parser->GetIndex(zSTRING(names[g_testFrame / 120 % 3]));
    if (index < 0) return;
    item = zfactory->CreateItem(index);
    zVEC3 at = p->GetPositionWorld() + p->GetAtVectorWorld() * 110.0f;
    at[1] -= 60;
    item->SetPositionWorld(at);
    p->homeWorld->AddVob(item);
    Log("TEST picture %d puts %s down", g_testFrame - 400, names[g_testFrame / 120 % 3]);
  }
  // the action key of a person, for whatever looks at it
  if (part == 60) { if (item) p->SetFocusVob(item); key(0x1D, true); }
  if (part == 75) { key(0x1D, false); Log("TEST picture %d: the thing is %s", g_testFrame - 400, item && item->homeWorld ? "still there" : "gone"); }
#endif
}
void __fastcall Render_h(void*, void*);
static auto Hook_Render = Union::CreateHook((void*)At(0x0063DBE0, 0x006C86A0), &Render_h, Union::HookType::Hook_Detours);
void __fastcall Render_h(void* self, void* edx) {
  ReadSettings();
  static bool on = g_wanted.on, held = false;
  const bool down = (GetAsyncKeyState(VK_F8) & 0x8000) && GetActiveWindow();
  if (down && !held) { on = !on; if (screen) screen->PrintTimedCX(600, zSTRING(on ? "zVisuals: on" : "zVisuals: off"), 1500, nullptr); }
  held = down;
  if (TestHour() >= 0 && ogame && ogame->GetWorldTimer()) {
    int& frames = g_testFrame;
    // monsters do not wait until the pictures are done
    if (oCNpc::player) { oCNpc::player->attribute[NPC_ATR_HITPOINTS] = oCNpc::player->attribute[NPC_ATR_HITPOINTSMAX]; oCNpc::player->SetFlag(2); }
    // setting the time is expensive: all people get their daily routine again
    int hour = 0, minute = 0;
    ogame->GetWorldTimer()->GetTime(hour, minute);
    if (hour != TestHour()) ogame->SetTime(ogame->GetWorldTimer()->GetDay(), TestHour(), 30);
    // ZVISUALS_BAG: open the inventory for a second, close it, and again. Its items are drawn in worlds of their own
    static const bool bag = GetEnvironmentVariableA("ZVISUALS_BAG", nullptr, 0) > 0;
    if (bag && oCNpc::player && frames > 200 && frames % 100 == 20) { OpenBag(); Log("TEST inventory open"); }
    if (bag && oCNpc::player && frames > 200 && frames % 100 == 80) { oCNpc::player->CloseInventory(); Log("TEST inventory closed"); }
    // look at the sun
    static const bool still = GetEnvironmentVariableA("ZVISUALS_STILL", nullptr, 0) > 0;
    if (!still && frames % 60 == 30 && oCNpc::player) {
      const zVEC3 at = oCNpc::player->GetPositionWorld();
      oCNpc::player->SetHeadingYWorld(zVEC3(at[0] + g_sunWay[0] * 1000, at[1], at[2] + g_sunWay[2] * 1000));
    }
    static ULONGLONG since = 0;
    if (frames % 150 == 0) {
      if (since) Log("TEST 150 pictures with zVisuals %s: %.1f ms each", on ? "on" : "off", (GetTickCount64() - since) / 150.0);
      since = GetTickCount64();
    }
    // measuring needs the effects all the time
    static const bool always = GetEnvironmentVariableA("ZVISUALS_PROFILE", nullptr, 0) > 0;
    on = frames++ / 150 % 2 == 1 || always;
    if (Film() >= 0) on = Film() == 1;
    // ZVISUALS_ONLY=0: off all the time
    static const bool never = [] { char v[8] = {}; return GetEnvironmentVariableA("ZVISUALS_ONLY", v, sizeof(v)) > 0 && atoi(v) == 0; }();
    if (never) on = false;
  }
  Use(on);
  // ZVISUALS_TIMES: how long each picture takes. The mean hides a picture that stands still
  static const bool times = GetEnvironmentVariableA("ZVISUALS_TIMES", nullptr, 0) > 0;
  if (times && ogame) {
    static LARGE_INTEGER last{}, second{};
    static std::vector<float> all;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (!second.QuadPart) QueryPerformanceFrequency(&second);
    const float ms = (now.QuadPart - last.QuadPart) * 1000.0f / second.QuadPart;
    last = now;
    if (g_testFrame > 200) all.push_back(ms);
    if (all.size() == 600) {
      std::vector<float> s = all;
      std::sort(s.begin(), s.end());
      float sum = 0;
      for (float x : s) sum += x;
      Log("TIMES %s: mean %.2f, median %.2f, 95%% %.2f, 99%% %.2f, slowest %.1f %.1f %.1f ms, more than twice the median: %d of 600", g_set.on ? "on" : "off", sum / 600, s[300], s[570], s[594], s[599], s[598], s[597], (int)(s.end() - std::upper_bound(s.begin(), s.end(), s[300] * 2)));
      all.clear();
    }
  }
  if (TestTake() >= 0) TakeItem();
  Hook_Render(self, edx);
  // every single picture, with the interface
  if (TestTake() >= 0 && g_testFrame >= 400 && g_testFrame < 400 + TestTake()) { char path[64]; sprintf(path, "zVisuals-f%04d.bmp", g_testFrame - 400); Post_Save(path, true); }
}

// The world has been drawn, the interface has not
static zCCamera* g_camera = nullptr;
static bool g_early = false;
static float g_wetNow = 0;
static Place g_place{};
static Lamps g_lamps{};
static bool g_personShadows = false;
static View Eye() {
  float x = 90, y = 60;
  g_camera->GetFOV(x, y);
  return { g_camera->nearClipZ, g_camera->farClipZ, tanf(x * 0.00872665f), tanf(y * 0.00872665f) };
}
// A save can be loaded in the middle of a picture. The game has a new camera then, and the one of this picture is gone
static bool Alive(const zCCamera& camera) { return ogame && (ogame->GetCamera() == &camera || zCCamera::activeCam == &camera); }
// The new camera usually gets the memory of the old one, and then nothing happens. For the test the old memory is overwritten instead,
// as if something else had been faster. zCSession::CamInit makes the new camera
static void __fastcall CamInit_h(zCSession*, void*);
using CamInitHook = decltype(Union::CreateHook((void*)At(0x005B7560, 0x005DEA80), &CamInit_h, Union::HookType::Hook_Detours));
static CamInitHook* g_camInit = nullptr;
static void __fastcall CamInit_h(zCSession* session, void* edx) {
  zCCamera* const old = session->camera;
  session->camera = nullptr;
  (*g_camInit)(session, edx);
  Log("TEST old camera %p, new camera %p", old, session->camera);
  if (!old) return;
  ((void(__thiscall*)(zCCamera*))At(0x005360C0, 0x0054A290))(old);
  memset((void*)old, 0xF1, 0x924);
}
// for tests: ZVISUALS_NEST = load slot 18 when the world has been drawn, but not yet the rest of the picture. 1 = without the check for the camera
static int NestTest() {
  static const int nest = [] {
    char v[8] = {};
    return GetEnvironmentVariableA("ZVISUALS_NEST", v, sizeof(v)) > 0 ? atoi(v) : -1;
  }();
  return nest;
}
void __fastcall WorldRender_h(void*, void*, zCCamera&);
static auto Hook_WorldRender = Union::CreateHook((void*)At(0x005F3EC0, 0x00621700), &WorldRender_h, Union::HookType::Hook_Detours);
void __fastcall WorldRender_h(void* world, void* edx, zCCamera& camera) {
  // Items are drawn in small worlds of their own: in the inventory, and by other plugins (Hedin's Quick Loot shows what was taken) even in the
  // middle of our picture. That one is not ours, and it must not end ours
  if (!ogame || world != ogame->GetGameWorld()) {
    zCCamera* const camera_ = g_camera;
    const bool early = g_early, inside = camera_ != nullptr;
    if (TestTake() >= 0 && g_testFrame >= 400) { static int told = 0; if (told++ < 6) Log("TEST picture %d: another world, %s", g_testFrame - 400, inside ? "inside of the picture" : "outside"); }
    g_camera = nullptr;
    if (inside) Post_Aside(true);
    Hook_WorldRender(world, edx, camera);
    if (inside) Post_Aside(false);
    g_camera = camera_;
    g_early = early;
    return;
  }
  zMAT4 before{};
  zCVob* const eyes = Film() >= 0 && ogame && world == ogame->GetGameWorld() ? camera.connectedVob : nullptr;
  if (eyes) {
    zMAT4& m = eyes->trafoObjToWorld;
    before = m;
    FilmCamera(m);
  }
  zMAT4 seen{};
  zCVob* const still = !eyes && TestHour() >= 0 && ogame && world == ogame->GetGameWorld() ? camera.connectedVob : nullptr;
  if (still) { seen = still->trafoObjToWorld; StillCamera(still->trafoObjToWorld); }
  struct Back { zCVob* v; zMAT4& m; ~Back() { if (v) v->trafoObjToWorld = m; } } back{ still, seen };
  const bool ours = g_set.shader && ogame && world == ogame->GetGameWorld();
  if (ours) {
    g_camera = &camera;
    Post_Begin();
    // the lights for the relief
    const Sun sun = SunNow(camera, 1, 1);
    g_lamps = LampsNow(camera);
    const Lamps& lamps = g_lamps;
    const Place place = PlaceNow(camera);
    g_wetNow = place.weather[1];
    g_place = place;
    Post_World(place);
    g_personShadows = g_set.sunShadows > 0 && place.clouds[3] * place.rain[3] > 0.05f;
    const float light[4] = { sun.way[0], sun.way[1], sun.way[2], place.clouds[3] * SunOpen() * (1 - 0.7f * place.clouds[1]) };
    float lamp[4] = { 0, 0, 0, 1 };
    if (lamps.color[0][0] + lamps.color[0][1] + lamps.color[0][2] > 0) memcpy(lamp, lamps.place[0], 16);
    const float up[4] = { place.world[1][0], place.world[1][1], place.world[1][2], 0 };
    Post_ReliefLight(light, lamp, up);
  }
  // At the end of its drawing the engine moves the camera on for the next picture. What comes after that still belongs to this one
  Place seenPlace{};
  Sun seenSun{};
  auto remember = [&] { if (!ours) return; const View eye = Eye(); seenSun = SunNow(camera, eye.halfWidth, eye.halfHeight); seenPlace = PlaceNow(camera); };
  g_early = false;
  // for tests: ZVISUALS_SHORE = stand at the nearest shore and look down at it
  static const bool shore = GetEnvironmentVariableA("ZVISUALS_SHORE", nullptr, 0) > 0;
  if (shore && TestHour() >= 0 && ogame && world == ogame->GetGameWorld() && oCNpc::player && camera.connectedVob) {
    static float at[3] = {}, out[2] = {};
    static bool found = false;
    if (g_testFrame % 150 == 20) {
      const zVEC3 p = oCNpc::player->GetPositionWorld();
      const float here[3] = { p[0], p[1], p[2] };
      found = Scene_Shore(here, at, out);
      if (found) Log("TEST shore at %.0f %.0f %.0f", at[0], at[1], at[2]);
    }
    if (found) {
      // along the shore, a little on land, the water on the right
      const float ahead[2] = { out[1], -out[0] }, down = 0.62f, c = cosf(down), s = sinf(down);
      zMAT4& m = camera.connectedVob->trafoObjToWorld;
      const float right[3] = { ahead[1], 0, -ahead[0] }, look[3] = { ahead[0] * c, -s, ahead[1] * c }, up[3] = { ahead[0] * s, c, ahead[1] * s };
      const float eye[3] = { at[0] - ahead[0] * 330 - out[0] * 40, at[1] + 330, at[2] - ahead[1] * 330 - out[1] * 40 };
      for (int i = 0; i < 3; i++) { m[i][0] = right[i]; m[i][1] = up[i]; m[i][2] = look[i]; m[i][3] = eye[i]; }
    }
  }
  remember();
  { Watch watch("world with early"); Hook_WorldRender(world, edx, camera); }
  struct End { ~End() { Post_End(); } } end;
  static bool loading = false;
  if (NestTest() >= 0 && ours && !loading && g_testFrame % 300 == 250 && gameMan) {
    loading = true;
    Log("TEST load at the end of the world");
    if (!g_camInit) g_camInit = new CamInitHook(Union::CreateHook((void*)At(0x005B7560, 0x005DEA80), &CamInit_h, Union::HookType::Hook_Detours));
    gameMan->Read_Savegame(18);
    loading = false;
  }
  if (!Alive(camera)) {
    if (NestTest() >= 0) Log("TEST the camera was replaced while the picture was drawn");
    if (NestTest() != 1) { g_camera = nullptr; return; }
  }
  if (TestHour() >= 0 && ogame && world == ogame->GetGameWorld()) SunNow(camera, 1, 1);
  if (ours) { g_camera = &camera; const View eye = Eye(); Post_Late(eye, seenSun, seenPlace); }
  if (eyes) { eyes->trafoObjToWorld = before; g_camera = nullptr; return; }
  // ZVISUALS_SERIES: a picture every sixth of a second, for what changes with time
  static const bool series = GetEnvironmentVariableA("ZVISUALS_SERIES", nullptr, 0) > 0;
  if (series && g_testFrame % 300 >= 180 && g_testFrame % 10 == 0 && ogame && world == ogame->GetGameWorld()) { char path[64]; sprintf(path, "zVisuals-%02d-s%02d.bmp", g_testFrame / 300, g_testFrame % 300 / 10 - 18); Post_Save(path); }
  // two moments of the same view show what moves in the wind
  if (g_testFrame % 300 == 286 && ogame && world == ogame->GetGameWorld()) { char path[64]; sprintf(path, "zVisuals-%02d-wind.bmp", g_testFrame / 300); Post_Save(path); }
  // the last picture of each part of a test
  if (g_testFrame % 150 == 148 && ogame && world == ogame->GetGameWorld()) {
    char path[64];
    sprintf(path, "zVisuals-%02d-%s.bmp", g_testFrame / 300, g_set.on ? "on" : "off");
    Post_Save(path);
  }
  g_camera = nullptr;
}

// zCRnd_D3D::RenderAlphaSortList: water, smoke, glass. It is called seven times in a picture: for the sky, for the world, for
// rain. The one that counts comes from the sky after the world has been drawn (under a roof
// 0x005E02D9, outdoors 0x005E0489). At the end of the picture (0x00621847) it is
// called once more, for worlds without a sky. Gothic I calls it only there
static bool ByTheWorld(unsigned from) {
#if defined(__G1)
  return from == 0x005F3FBA;
#else
  return from == 0x005E02D9 || from == 0x005E0489 || from == 0x00621847;
#endif
}
void __fastcall SeeThrough_h(void*, void*);
static auto Hook_SeeThrough = Union::CreateHook((void*)At(0x00718770, 0x00650A60), &SeeThrough_h, Union::HookType::Hook_Detours);

// Water first and alone, then its shader, then smoke and glass and everything else over it
static void DrawWater(zCRnd_D3D* renderer, void* edx, const View& eye, const Sun& sun, const Place& place) {
  // zCRndAlphaSortObject_WorldPoly: a polygon of the world. It is the second thing after the head of the list entry
  struct WorldPoly { void** table; zCRndAlphaSortObject* next; float distance; zCPolygon* poly; };
  void** const kWorldPoly = (void**)At(0x007D4798, 0x00832BC8);
  int& waiting = *(int*)At(0x008CE91C, 0x0099AA70);
  int& drawn = *(int*)At(0x008CE928, 0x0099AA7C);
  auto& bucket = renderer->xd3d_alphaSortBucket;
  // 0 = no water, 1 = a lake, a pond or a river, 2 = the sea. The sea has one height and never the texture of a swamp
  static std::unordered_map<zCTexture*, bool> swamps;
  static unsigned world = 0;
  if (world != Scene_Known()) { world = Scene_Known(); swamps.clear(); }
  auto kind = [&](zCRndAlphaSortObject* o) {
    if (*(void***)o != kWorldPoly) return 0;
    const zCPolygon* p = ((WorldPoly*)o)->poly;
    if (!p || !p->material || p->material->matGroup != zMAT_GROUP_WATER) return 0;
    if (!p->vertex || p->polyNumVert < 1 || fabsf(p->vertex[0]->position[1] - place.sea[3]) > 100) return 1;
    zCTexture* texture = p->material->texture;
    const auto known = swamps.find(texture);
    if (known != swamps.end()) return known->second ? 1 : 2;
    const zSTRING name = texture ? texture->GetObjectName() : zSTRING("");
    return (swamps[texture] = name.ToChar() && strstr(name.ToChar(), "SWAMP")) ? 1 : 2;
  };
  auto isWater = [&](zCRndAlphaSortObject* o) { return kind(o) != 0; };
  // water that falls has been drawn already, better than the game does it
  if (Post_HasRock() && Falls_Any() && drawn == 0) {
    int gone = 0;
    for (int i = 0; i < MAXBUCKETS; i++) for (zCRndAlphaSortObject** o = &bucket[i]; *o;) {
      if (*(void***)*o == kWorldPoly && ((WorldPoly*)*o)->poly && Scene_IsFall(((WorldPoly*)*o)->poly)) { *o = (*o)->nextSortObject; gone++; }
      else o = &(*o)->nextSortObject;
    }
    waiting -= gone;
  }
  int water = 0;
  for (auto* o : bucket) for (; o; o = o->nextSortObject) water += isWater(o);
  if (TestHour() >= 0 && g_testFrame % 150 == 140) {
    int all = 0, polys = 0, groups[8] = {}; std::string names;
    for (auto* o : bucket) for (; o; o = o->nextSortObject) {
      all++;
      if (*(void***)o == kWorldPoly) { polys++; auto* p = ((WorldPoly*)o)->poly; if (p && p->material) { groups[p->material->matGroup & 7]++; if (names.size() < 150 && p->material->texture && names.find(p->material->texture->GetObjectName().ToChar()) == std::string::npos) names += std::string(" ") + p->material->texture->GetObjectName().ToChar(); } }
    }
    Log("TEST see-through: %d, of the world %d (%d waiting, %d drawn), water %d, groups %d %d %d %d %d %d %d,%s", all, polys, waiting, drawn, water, groups[0], groups[1], groups[2], groups[3], groups[4], groups[5], groups[6], names.c_str());
  }
  // the height of the nearest lake, for its wet shore
  float lake = -1e6f, nearest = 3500, nearestSea = 1e6f;
  for (auto* o : bucket) for (; o; o = o->nextSortObject) if (const int what = kind(o)) {
    const zCPolygon* p = ((WorldPoly*)o)->poly;
    if (!p->vertex || fabsf(p->polyPlane.normal[1]) < 0.95f) continue;
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }, away = 0;
    for (int k = 0; k < p->polyNumVert; k++) for (int c = 0; c < 2; c++) { const float v = p->vertex[k]->position[c * 2]; lo[c] = std::min(lo[c], v); hi[c] = std::max(hi[c], v); }
    for (int c = 0; c < 2; c++) { const float e = place.world[c * 2][3], d = std::max({ lo[c] - e, e - hi[c], 0.0f }); away += d * d; }
    away = sqrtf(away);
    if (what == 2) nearestSea = std::min(nearestSea, away);
    else if (away < nearest) { nearest = away; lake = p->vertex[0]->position[1]; }
  }
  // a pond as high as the sea has no surf
  Post_Shore(fabsf(lake - place.sea[3]) < 100 && nearest < nearestSea ? -1e6f : place.sea[3], lake);
  if (!water) return;
  for (int wanted = 1; wanted <= 2; wanted++) {
    int count = 0;
    for (auto* o : bucket) for (; o; o = o->nextSortObject) count += kind(o) == wanted;
    if (!count) continue;
    if (drawn != 0 || !Post_WaterBegin(eye)) return;

    zCRndAlphaSortObject* rest[MAXBUCKETS];
    for (int i = 0; i < MAXBUCKETS; i++) {
      zCRndAlphaSortObject* o = bucket[i], ** toWater = &bucket[i], ** toRest = &rest[i];
      while (o) {
        zCRndAlphaSortObject* const next = o->nextSortObject;
        auto**& to = kind(o) == wanted ? toWater : toRest;
        *to = o;
        to = &o->nextSortObject;
        o = next;
      }
      *toWater = nullptr;
      *toRest = nullptr;
    }
    // the engine draws polygons in heaps, and the last heap when it has seen as many as it knows of
    const int all = waiting, polys = renderer->xd3d_numAlphaPolys;
    waiting = count;
    Hook_SeeThrough(renderer, edx);
    waiting = all - count;
    drawn = 0;
    renderer->xd3d_numAlphaPolys = polys;
    for (int i = 0; i < MAXBUCKETS; i++) bucket[i] = rest[i];
    Place here = place;
    if (wanted == 1) here.sea[3] = -1e6f;
    Post_WaterEnd(eye, sun, here);
  }
}

void __fastcall SeeThrough_h(void* renderer, void* edx) {
  const unsigned from = (unsigned)_ReturnAddress();
  if (g_camera && !Alive(*g_camera) && NestTest() != 1) g_camera = nullptr;
  if (g_camera && !g_early && ByTheWorld(from)) {
    g_early = true;
    const View eye = Eye();
    const Sun sun = SunNow(*g_camera, eye.halfWidth, eye.halfHeight);
    const Lamps& lamps = g_lamps;
    const Place place = PlaceNow(*g_camera);
    Post_Early(eye, sun, lamps, place);
    DrawWater((zCRnd_D3D*)renderer, edx, eye, sun, place);
  }
  Hook_SeeThrough(renderer, edx);
}

// zCOutdoorRainFX::RenderParticles
void __fastcall Rain_h(void*, void*, void*, zCOLOR);
static auto Hook_Rain = Union::CreateHook((void*)At(0x005B93F0, 0x005E25D0), &Rain_h, Union::HookType::Hook_Detours);
void __fastcall Rain_h(void* rain, void* edx, void* context, zCOLOR color) {
  // for tests: a dry night
  static const bool dry = GetEnvironmentVariableA("ZVISUALS_DRY", nullptr, 0) > 0;
  if (dry) return;
  const bool on = g_set.on && g_set.shader;
  if (on) Post_Rain(true);
  Hook_Rain(rain, edx, context, color);
  if (on) Post_Rain(false);
}

// ================================================================ the clouds of the game
// The sky has layers with a texture each: stars, clouds. The shader draws better clouds, so those of the game stay away
// The stars of the night have clouds painted into them, so they go as well: the shader has stars of its own
zCSkyControler_Outdoor* Sky();
bool IsDark(zCSkyControler_Outdoor* sky);
static bool IsCloud(zCSkyState*) {
  if (!Post_HasClouds()) return false;
  // places that the story wants to be dark keep their sky
  auto* sky = Sky();
  return sky && !IsDark(sky);
}
void __fastcall SkyPoly_h(zCSkyLayer*, void*, zCSkyState*);
static auto Hook_SkyPoly = Union::CreateHook((void*)At(0x005BEE20, 0x005E4E30), &SkyPoly_h, Union::HookType::Hook_Detours);
void __fastcall SkyPoly_h(zCSkyLayer* layer, void* edx, zCSkyState* state) {
  if (!IsCloud(state)) Hook_SkyPoly(layer, edx, state);
}
// Gothic I has no dome
#if !defined(__G1)
void __fastcall SkyDome_h(zCSkyLayer*, void*, zCSkyState*);
static auto Hook_SkyDome = Union::CreateHook((void*)0x005E5240, &SkyDome_h, Union::HookType::Hook_Detours);
void __fastcall SkyDome_h(zCSkyLayer* layer, void* edx, zCSkyState* state) {
  if (!IsCloud(state)) Hook_SkyDome(layer, edx, state);
}
#endif

// the grey ones that come with rain
void __fastcall SkyRain_h(zCSkyLayer*, void*, zCOLOR);
static auto Hook_SkyRain = Union::CreateHook((void*)At(0x005BF230, 0x005E5D00), &SkyRain_h, Union::HookType::Hook_Detours);
void __fastcall SkyRain_h(zCSkyLayer* layer, void* edx, zCOLOR color) {
  if (!IsCloud(nullptr)) Hook_SkyRain(layer, edx, color);
}

// ================================================================ wind
// The engine can bend trees and bushes in the wind, but hardly anything in the world asks for it. Plants get it only while they are drawn,
// so nothing of it can get into a saved game
static bool IsPlant(zCVisual* visual) {
  // the engine may use an address again for something else, so the name is kept with it, and looked at again every now and then
  static std::unordered_map<zCVisual*, std::pair<std::string, bool>> known;
  static unsigned calls = 0;
  if (++calls % 16) {
    const auto it = known.find(visual);
    if (it != known.end()) return it->second.second;
  }
  const zSTRING name = visual->GetVisualName();
  const char* text = name.ToChar();
  if (!text) return false;
  auto& k = known[visual];
  if (k.first != text) {
    k.first = text;
    k.second = false;
    for (const char* part : { "TREE", "BUSH", "GRASS", "PLANT", "FERN", "WEED", "REED", "LEAF", "FLOWER", "WHEAT", "CORN", "SHRUB", "TANNE", "FARN", "BAUM", "BUSCH", "STRAUCH", "SPRUCE", "PINE_", "OAK" }) k.second |= strstr(text, part) != nullptr;
    // dead wood does not bend
    for (const char* part : { "TRUNK", "STUMP", "LOG", "ROOT", "DEAD", "CUT", "STONE", "ROCK", "POT", "WOOD", "STAMM", "STUMPF", "STEIN" }) k.second &= strstr(text, part) == nullptr;
    if (k.second && TestHour() >= 0) { static int n = 0; if (n++ < 25) Log("TEST plant %s", text); }
  }
  return k.second;
}
// what something is made of, by the name of its picture. See Post_Detail
static const int kBark = 9;
static float LeafOf(zCMaterial* material);
static int MadeOf(zCMaterial* material) {
  zCTexture* texture = material ? material->texture : nullptr;
  if (!texture) return -1;
  // the engine may use an address again for something else
  static std::unordered_map<zCTexture*, int> known;
  static unsigned world = 0, calls = 0;
  if (world != Scene_Known() || ++calls > 400000) { world = Scene_Known(); calls = 0; known.clear(); }
  const auto it = known.find(texture);
  if (it != known.end()) return it->second;
  const zSTRING name = texture->GetObjectName();
  const char* text = name.ToChar();
  auto has = [&](std::initializer_list<const char*> parts) { for (const char* p : parts) if (text && strstr(text, p)) return true; return false; };
  int kind = -1;
  if (has({ "WATER", "LAVA", "GLASS", "SKY", "WINDOW", "ICE" })) kind = -1;
  else if (has({ "BARK", "RINDE", "STAMM", "LOG", "TRUNK", "BAUM" })) kind = kBark;
  else if (has({ "WOOD", "HOLZ", "PLANK", "BRETT", "TREE", "BEAM", "BALKEN", "ROOF", "DACH", "DOOR", "CHEST", "BARREL", "FASS", "TABLE", "CRATE", "KISTE", "FENCE", "BOARD" })) kind = 2;
  else if (has({ "STONE", "STEIN", "ROCK", "FELS", "WALL", "BRICK", "MAUER", "CASTLE", "CAVE", "HOEHLE", "MARBLE", "MINE", "RUIN", "TOWER", "PFLASTER", "TEMPLE" })) kind = 0;
  else if (has({ "GROUND", "BODEN", "ERDE", "SOIL", "DIRT", "SAND", "PATH", "WEG", "GRASS", "GRAS", "WIESE", "MUD", "MOSS", "LEAVES", "SNOW", "ACKER", "FIELD", "STRAND", "SWAMP" })) kind = 1;
  else if (has({ "PLASTER", "PUTZ", "CLOTH", "CARPET", "TEPPICH", "STOFF", "CURTAIN", "BED", "LEATHER", "STRAW", "STROH" })) kind = 3;
  else if (!texture->hasAlpha) kind = 3;
  return known[texture] = kind;
}
int __fastcall VobRender_h(zCVob*, zTRenderContext&);
static auto Hook_VobRender = Union::CreateHook((void*)At(0x005D6090, 0x006015D0), &VobRender_h, Union::HookType::Hook_Detours);
// zCRenderManager::PackVB: draws the polygons of the world
void __fastcall Pack_h(void*, void*, void*);
static auto Hook_Pack = Union::CreateHook((void*)At(0x005B2D60, 0x005D9700), &Pack_h, Union::HookType::Hook_Detours);
void __fastcall Pack_h(void* manager, void* polygons, void* shader) {
  const bool relief = g_camera && !g_early && g_set.relief > 0;
  bool bark = false;
  if (relief) {
    // all polygons of one call have the same picture
    auto& list = *(zCArray<zCPolygon*>*)polygons;
    const int kind = list.GetNum() > 0 && list[0] ? MadeOf(list[0]->material) : -1;
    bark = kind == kBark;
    const int shape = list.GetNum() > 0 && list[0] ? Scene_Shape(list[0]) : 0;
    Post_Picture(list.GetNum() > 0 && list[0] && list[0]->material ? list[0]->material->texture : nullptr, Post_HasRock() && shape != SHAPE_NONE && shape != SHAPE_ROCK && shape != SHAPE_STONE && shape != SHAPE_BEAMS, shape == SHAPE_BEAMS);
    Post_Detail(kind == kBark ? -1 : kind, true);
  }
  // round logs and bark are drawn with all their folds already
  if (relief) Post_Relief((bark ? 0.9f : 1.9f) * g_set.relief, 0.5f * g_set.gloss, g_wetNow);
  float leaves = 0;
  if (relief && g_set.wind > 0) { auto& list = *(zCArray<zCPolygon*>*)polygons; leaves = list.GetNum() > 0 && list[0] ? LeafOf(list[0]->material) : 0; }
  const float nowhere[4] = {};
  if (leaves > 0) Post_Plant(nowhere, leaves, true);
  Hook_Pack(manager, polygons, shader);
  if (leaves > 0) Post_Plant(nullptr, 0, false);
  if (relief) { Post_Relief(0, 0, 0); Post_Picture(nullptr, false, false); }
}

// the round spot below people and things: not together with real shadows
void __fastcall GroundShadow_h(zCVob*, zTRenderContext&);
static auto Hook_GroundShadow = Union::CreateHook((void*)At(0x005D5880, 0x00600CD0), &GroundShadow_h, Union::HookType::Hook_Detours);
void __fastcall GroundShadow_h(zCVob* vob, zTRenderContext& context) {
  if (!(g_camera && g_personShadows && context.distVobToCam < 2600)) Hook_GroundShadow(vob, context);
}

// leaves in the world itself, by the name of their picture: how far they move, 0 = not at all
static float LeafOf(zCMaterial* material) {
  zCTexture* texture = material ? material->texture : nullptr;
  if (!texture || !texture->hasAlpha) return 0;
  static std::unordered_map<zCTexture*, float> known;
  static unsigned world = 0;
  if (world != Scene_Known()) { world = Scene_Known(); known.clear(); }
  const auto it = known.find(texture);
  if (it != known.end()) return it->second;
  const zSTRING name = texture->GetObjectName();
  const char* text = name.ToChar();
  float much = 0;
  for (const char* part : { "TREE", "NEEDLE", "BRANCH", "LEAF", "LEAVE", "BUSH", "TANNE", "FARN", "FERN", "GRASS", "PLANT", "WEED", "REED" }) if (text && strstr(text, part)) much = 1;
  // ivy holds on to its wall
  for (const char* part : { "IVY", "VINE", "EFEU" }) if (text && strstr(text, part)) much = 0.16f;
  for (const char* part : { "BARK", "TRUNK", "WATER", "FENCE", "ZAUN", "NET" }) if (text && strstr(text, part)) much = 0;
  return known[texture] = much;
}
static int DrawVob(zCVob* vob, zTRenderContext& context) {
  float depth = 0;
  // things that stand around get depth. People only get gloss and the folds of their clothes, and items nothing
  if (g_camera && !g_early && g_set.relief > 0 && vob->visual && vob->type != zVOB_TYPE_ITEM) {
    if (zDYNAMIC_CAST<zCProgMeshProto>(vob->visual)) depth = 1.0f;
    else if (zDYNAMIC_CAST<zCModel>(vob->visual)) depth = 0.35f;
  }
  bool tree = false;
  float folds = 1;
  if (depth >= 1) {
    auto* mesh = zDYNAMIC_CAST<zCProgMeshProto>(vob->visual);
    const int kind = mesh && mesh->numSubMeshes > 0 ? MadeOf(mesh->subMeshList[0].material) : -1;
    Post_Detail(kind == kBark ? -1 : kind, false);
    if (kind == kBark) folds = 0.5f;
    const zTBBox3D& b = vob->bbox3D;
    const float high = b.maxs[1] - b.mins[1];
    tree = high > 260 && IsPlant(vob->visual);
    if (tree) {
      // the crown: the upper part of the box
      const float at[3] = { (b.mins[0] + b.maxs[0]) / 2 - g_place.world[0][3], b.mins[1] + high * 0.60f - g_place.world[1][3], (b.mins[2] + b.maxs[2]) / 2 - g_place.world[2][3] };
      float crown[8] = {};
      for (int i = 0; i < 3; i++) crown[i] = at[0] * g_place.world[0][i] + at[1] * g_place.world[1][i] + at[2] * g_place.world[2][i];
      crown[3] = std::max({ b.maxs[0] - b.mins[0], b.maxs[2] - b.mins[2], high * 0.8f }) * 0.5f;
      const float own = fabsf(vob->trafoObjToWorld[0][3] * 0.0137f + vob->trafoObjToWorld[2][3] * 0.0211f);
      crown[4] = own - floorf(own);
      Post_Crown(crown);
    }
  }
  else Post_Detail(depth > 0 ? 3 : -1, false);
  if (depth > 0) Post_Relief(depth * folds * g_set.relief, g_set.gloss, g_wetNow * 0.6f);
  // people within the reach of the detailed shadows
  const bool person = depth > 0 && depth < 1 && g_personShadows && context.distVobToCam < 2600;
  if (person) Post_Person(true, &g_place);
  const bool plant = depth >= 1 && g_set.wind > 0 && Post_OwnWind() && vob->type == zVOB_TYPE_NORMAL && IsPlant(vob->visual);
  if (plant) {
    const zTBBox3D& b = vob->bbox3D;
    const float high = b.maxs[1] - b.mins[1], at[4] = { vob->trafoObjToWorld[0][3], b.mins[1], vob->trafoObjToWorld[2][3], std::max(high, 20.0f) };
    Post_Plant(at, 1, high > 420);
  }
  const int result = Hook_VobRender(vob, context);
  if (plant) Post_Plant(nullptr, 0, false);
  if (person) Post_Person(false, nullptr);
  if (depth > 0) Post_Relief(0, 0, 0);
  if (tree) Post_Crown(nullptr);
  return result;
}
int __fastcall VobRender_h(zCVob* vob, zTRenderContext& context) {
#if defined(__G1)
  // the engine of Gothic I cannot bend anything
  return DrawVob(vob, context);
#else
  if (g_set.wind <= 0 || Post_OwnWind() || !vob->visual || vob->m_AniMode != zVISUAL_ANIMODE_NONE || vob->type != zVOB_TYPE_NORMAL || !IsPlant(vob->visual)) return DrawVob(vob, context);
  const float strength = vob->m_aniModeStrength;
  vob->m_AniMode = zVISUAL_ANIMODE_WIND;
  vob->m_aniModeStrength = 0.6f * g_set.wind;
  const int result = DrawVob(vob, context);
  vob->m_AniMode = zVISUAL_ANIMODE_NONE;
  vob->m_aniModeStrength = strength;
  return result;
#endif
}

} // namespace ENGINE

BOOL WINAPI DllMain(HMODULE, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH && GetGameVersion() != ENGINE_VERSION) return FALSE;
  if (reason == DLL_PROCESS_ATTACH) ENGINE::Post_Start();
  return TRUE;
}
