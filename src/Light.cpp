// The light outdoors. The engine lights everything there with a table of 256 colors: how much light a place gets -> which color it has at
// this time of the day (zCSkyControler_Outdoor::CalcPolyLightCLUT). In the middle of the night its brightest color is 40 / 60 / 210: red
// and green are almost gone, and what is in the shade is black. The fog is 5 / 5 / 20, so nothing stands out against the distance either.
//
// Here the table gets a cool moonlight that keeps the colors of things apart and lifts the shadows, and the fog gets a little light.

#include <Windows.h>
#include <Union/Hook.h>
#include <ZenGin/zGothicAPI.h>
#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>
#include "Visuals.h"
#include "Scene.h"

namespace ENGINE {

// places that the story wants to be dark. Gothic I has none
bool IsDark(zCSkyControler_Outdoor* sky) {
#if defined(__G1)
  (void)sky;
  return false;
#else
  return sky->m_bDarkSky != 0;
#endif
}

struct Rgb { float r, g, b; };
static Rgb Mix(const Rgb& a, const Rgb& b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }

// ================================================================ the light
// the brightest color of the table in the middle of the night
static const Rgb kMoon = { 84, 104, 172 };
// what even the darkest places get
static const Rgb kShade = { 9, 12, 24 };
static const Rgb kFog = { 15, 21, 41 };

// 0 = day, 1 = the middle of the night. From the color that the engine has calculated for this moment, so that dusk and dawn are smooth
static float Night(const zVEC3& light) {
  const float brightness = 0.299f * light[0] + 0.587f * light[1] + 0.114f * light[2];
  const float t = std::clamp((165.0f - brightness) / 85.0f, 0.0f, 1.0f);
  return t * t * (3 - 2 * t);
}

static unsigned char Byte(float f) { return (unsigned char)std::clamp(f, 0.0f, 255.0f); }

void __fastcall CalcTable_h(zCSkyControler_Outdoor*, void*, const zVEC3&, const zVEC3&);
static auto Hook_CalcTable = Union::CreateHook((void*)At(0x005BE980, 0x005E93C0), &CalcTable_h, Union::HookType::Hook_Detours);
void __fastcall CalcTable_h(zCSkyControler_Outdoor* sky, void* edx, const zVEC3& dark, const zVEC3& light) {
  Hook_CalcTable(sky, edx, dark, light);
  // places that the story wants to be dark
  if (IsDark(sky)) return;
  const float night = Night(light) * g_set.night;
  if (night <= 0) return;
  const float half = std::min(night, 1.0f), more = std::max(0.0f, night - 1);
  for (int i = 0; i < 256; i++) {
    zCOLOR& c = sky->polyLightCLUT[i];
    const float t = i / 255.0f;
    // the curve lifts the dark half more than the bright one
    const float lit = powf(t, 0.85f) * (1 + 0.45f * more);
    const Rgb moon = { kShade.r * (1 + more) + kMoon.r * lit, kShade.g * (1 + more) + kMoon.g * lit, kShade.b * (1 + more) + kMoon.b * lit };
    const Rgb now = Mix({ (float)c.r, (float)c.g, (float)c.b }, moon, half);
    // never darker than the original
    c.r = std::max(c.r, Byte(now.r));
    c.g = std::max(c.g, Byte(now.g));
    c.b = std::max(half > 0.99f ? (unsigned char)0 : c.b, Byte(now.b));
  }
}

static float g_night = 0;
float NightNow() {
  // slowly, so that a door does not work like a switch
  static float now = 0;
  static ULONGLONG before = 0;
  const ULONGLONG time = GetTickCount64();
  const float step = std::min((time - before) / 1500.0f, 1.0f);
  before = time;
  const bool roof = oCNpc::player && oCNpc::player->GetSectorNameVobIsIn();
  const float goal = roof ? 0 : g_night;
  now += std::clamp(goal - now, -step, step);
  return now;
}

void __fastcall Interpolate_h(zCSkyControler_Outdoor*, void*);
static auto Hook_Interpolate = Union::CreateHook((void*)At(0x005BE4F0, 0x005E8C20), &Interpolate_h, Union::HookType::Hook_Detours);
void __fastcall Interpolate_h(zCSkyControler_Outdoor* sky, void* edx) {
  Hook_Interpolate(sky, edx);
  g_night = IsDark(sky) ? 0 : Night(sky->masterState.polyColor) * g_set.night;
  if (IsDark(sky)) return;
  const float night = g_night;
  if (night <= 0) return;
  zVEC3& fog = sky->masterState.fogColor;
  const float target[3] = { kFog.r, kFog.g, kFog.b };
  for (int i = 0; i < 3; i++) fog[i] = std::max(fog[i], fog[i] + (target[i] - fog[i]) * std::min(night, 1.5f));
}

// ================================================================ where the sun is, as in zCSkyControler_Outdoor::RenderPlanets (0x005E7830)
// From the world to what the camera sees. While it draws the sky, the game moves its camera to the middle of the world, so its own matrix
// is wrong at the very moment when the shader needs it. The thing that carries the camera stays where it is
static zMAT4 Seen(zCCamera& camera) {
  if (!camera.connectedVob) return camera.camMatrix;
  const zMAT4& t = camera.connectedVob->trafoObjToWorld;
  zMAT4 m = camera.camMatrix;
  for (int j = 0; j < 3; j++) {
    for (int k = 0; k < 3; k++) m[j][k] = t[k][j];
    m[j][3] = -(t[0][j] * t[0][3] + t[1][j] * t[1][3] + t[2][j] * t[2][3]);
  }
  return m;
}

// The sky of the world of the game. Not zCSkyControler::s_activeSkyControler: items in the inventory are drawn in small worlds with a sky
// of their own, and after they are gone that pointer still points to it until the next picture has begun
zCSkyControler_Outdoor* Sky() {
  zCWorld* world = ogame ? ogame->GetGameWorld() : nullptr;
  zCSkyControler* sky = world ? world->activeSkyControler : nullptr;
  static const bool test = GetEnvironmentVariableA("ZVISUALS_TEST", nullptr, 0) > 0;
  static int wrong = 0;
  if (test && sky && zCSkyControler::s_activeSkyControler != sky && wrong++ % 100 < 2) Log("TEST the active sky belongs to another world (%d)", wrong);
  return sky ? zDYNAMIC_CAST<zCSkyControler_Outdoor>(sky) : nullptr;
}

float g_sunWay[3] = {};
// 1 = the sun is up, less for the moon
static float g_sunLight = 0;
Sun SunNow(zCCamera& camera, float halfWidth, float halfHeight) {
  Sun s{};
  s.night = 1;
  auto* sky = Sky();
  if (!sky || IsDark(sky)) return s;
  float best = 0, other = 0;
  g_sunLight = 0;
  // 0 = sun, 1 = moon
  for (int i = 0; i < 2; i++) {
    zCSkyPlanet& planet = sky->planets[i];
    const float turn = ((sky->masterTime - 0.3f) * 1.25f + (i == 0 ? 0.5f : 0.0f)) * 6.2831853f;
    // around the axis, against the clock
    zVEC3 axis = planet.rotAxis, p = planet.pos;
    axis.Normalize();
    p.Normalize();
    const float c = cosf(-turn), k = sinf(-turn), along = axis[0] * p[0] + axis[1] * p[1] + axis[2] * p[2];
    const zVEC3 cross(axis[1] * p[2] - axis[2] * p[1], axis[2] * p[0] - axis[0] * p[2], axis[0] * p[1] - axis[1] * p[0]);
    zVEC3 at;
    for (int j = 0; j < 3; j++) at[j] = p[j] * c + cross[j] * k + axis[j] * along * (1 - c);
    if (i == 0) s.night = std::clamp((0.06f - at[1]) / 0.16f, 0.0f, 1.0f);
    // above the horizon
    const float up = std::clamp((at[1] + 0.06f) / 0.14f, 0.0f, 1.0f), strong = up * (i == 0 ? 1.0f : 0.40f);
    if (strong <= best) { other = strong; continue; }
    other = best;
    best = strong;
    g_sunLight = up * (i == 0 ? 1.0f : 0.13f);
    for (int j = 0; j < 3; j++) g_sunWay[j] = at[j];
    const zMAT4 m = Seen(camera);
    for (int j = 0; j < 3; j++) s.way[j] = m[j][0] * at[0] + m[j][1] * at[1] + m[j][2] * at[2];
    // low = red gold, high = almost white, the moon = pale blue
    const float high = std::clamp(at[1] / 0.55f, 0.0f, 1.0f);
    const Rgb color = i == 0 ? Mix({ 1.0f, 0.52f, 0.22f }, { 1.0f, 0.93f, 0.78f }, sqrtf(high)) : Rgb{ 0.55f, 0.68f, 1.0f };
    s.color[0] = color.r; s.color[1] = color.g; s.color[2] = color.b;
    // the air is thickest for a low sun
    s.air = strong * (i == 0 ? 1.0f - 0.55f * high : 0.6f);
    s.rays = strong;
  }
  // when the moon takes over from the sun, the light fades out and in again. Otherwise all shadows would jump at once
  const float alone = std::clamp((best - other) / 0.12f, 0.0f, 1.0f);
  g_sunLight *= alone;
  s.rays *= alone;
  const float rain = std::clamp(sky->rainFX.outdoorRainFXWeight, 0.0f, 1.0f);
  s.air *= g_set.air * (1 - 0.85f * rain);
  s.rays *= g_set.rays * 0.48f * (1 - 0.85f * rain);
  s.shape = halfWidth / halfHeight;
  if (s.way[2] > 0.05f) {
    s.x = 0.5f + s.way[0] / s.way[2] / halfWidth * 0.5f;
    s.y = 0.5f - s.way[1] / s.way[2] / halfHeight * 0.5f;
    // fade out when it leaves the picture
    const float outside = std::max(fabsf(s.x - 0.5f), fabsf(s.y - 0.5f));
    s.rays *= std::clamp((1.1f - outside) / 0.5f, 0.0f, 1.0f);
  }
  else s.rays = 0;
  return s;
}

// ================================================================ torches, fires, spells: the lights that the game itself knows, and flames
// Lights are not in the lists of things but in lists of their own, in every leaf of the tree of the world that they reach
static void CollectLights(zCBspBase* node, const zTBBox3D& box, std::vector<zCVobLight*>& out) {
  while (node) {
    for (int j = 0; j < 3; j++) if (node->bbox3D.mins[j] > box.maxs[j] || node->bbox3D.maxs[j] < box.mins[j]) return;
    if (node->nodeType == zBSP_LEAF) {
      auto& list = ((zCBspLeaf*)node)->lightVobList;
      for (int i = 0; i < list.GetNum(); i++) if (list[i]) out.push_back(list[i]);
      return;
    }
    CollectLights(((zCBspNode*)node)->front, box, out);
    node = ((zCBspNode*)node)->back;
  }
}

// how far a flame shines, 0 = no flame. Many fires have no light, only a brighter ground around them
static float FlameRangeByName(zCVob* vob);
// A fire that has gone out stays in the world for a while. Only one with particles burns
static bool Burns(zCVob* vob) {
  if (!vob->visual || !vob->showVisual) return false;
  auto* fx = zDYNAMIC_CAST<zCParticleFX>(vob->visual);
  return fx && fx->firstPart;
}
// particles that are neither smoke nor water
static bool IsMagic(zCVob* vob) {
  if (!Burns(vob)) return false;
  const zSTRING name = vob->visual->GetVisualName();
  const char* text = name.ToChar();
  if (!text) return false;
  for (const char* no : { "SMOKE", "WATER", "MIST", "FOG", "DUST", "STEAM", "RAIN", "FLY", "FLIES", "LEAF", "LEAVES" }) if (strstr(text, no)) return false;
  return true;
}
static float FlameRange(zCVob* vob) {
  // flames are particles. Asking for the name of each stone costs more than everything else here
  if (!Burns(vob)) return 0;
  return FlameRangeByName(vob);
}
static float FlameRangeByName(zCVob* vob) {
  const zSTRING name = vob->visual->GetVisualName();
  const char* text = name.ToChar();
  if (!text) return 0;
  // particles, not the wood
  const char* dot = strrchr(text, '.');
  if (!dot || _stricmp(dot, ".pfx") != 0 || strstr(text, "SMOKE") || strstr(text, "SPARK")) return 0;
  if (strstr(text, "CANDLE")) return 260;
  if (strstr(text, "TORCH")) return 600;
  return strstr(text, "FIRE") || strstr(text, "FLAME") ? 850.0f : 0.0f;
}

// How much of a lamp can be seen from the camera, 0 to 1. The glow of the air must not come through walls. Rays from the camera to the lamp
// and to places around it, a few in each picture, and slow changes, so that it does not switch when somebody walks past
static float Visible(const zVEC3& lamp, const zVEC3& eye) {
  struct Seen { float now = -1, goal = 0; ULONGLONG checked = 0, used = 0; int next = 0, open = 0; };
  static std::unordered_map<unsigned long long, Seen> known;
  static ULONGLONG cleaned = 0;
  static int rays = 0;
  static ULONGLONG frame = 0;
  const ULONGLONG time = GetTickCount64();
  // one ray crosses a world of 1.5 million polygons, so there are only two in each picture
  if (time != frame) { frame = time; rays = 0; }
  if (time - cleaned > 5000) { cleaned = time; for (auto i = known.begin(); i != known.end();) i = time - i->second.used > 5000 ? known.erase(i) : std::next(i); }
  unsigned long long key = 0;
  for (int j = 0; j < 3; j++) key = key << 21 | ((unsigned long long)(long long)floorf(lamp[j] / 40) & 0x1FFFFF);
  Seen& s = known[key];
  // five directions, one after the other. What has been found counts when all of them are done, and that takes a while with many lamps
  if (rays < 2 && time - s.checked > (s.now < 0 ? 0u : 60u)) {
    static const float kAround[5][3] = { { 0, 0, 0 }, { 55, 20, 0 }, { -55, 20, 0 }, { 0, 20, 55 }, { 0, 20, -55 } };
    const float* o = kAround[s.next];
    const zVEC3 way(lamp[0] + o[0] - eye[0], lamp[1] + o[1] - eye[1], lamp[2] + o[2] - eye[2]);
    const bool open = !ogame->GetGameWorld()->TraceRayNearestHit(eye, way, (zCVob*)nullptr, zTRACERAY_VOB_IGNORE | zTRACERAY_STAT_POLY | zTRACERAY_POLY_IGNORE_TRANSP | zTRACERAY_FIRSTHIT);
    rays++;
    s.open += open;
    // the first one alone decides for a lamp that is new
    if (s.now < 0) s.now = s.goal = open ? 1.0f : 0.0f;
    if (++s.next == 5) { s.goal = std::min(s.open / 3.0f, 1.0f); s.next = s.open = 0; }
    s.checked = time;
  }
  const float passed = s.used ? std::min((time - s.used) / 1000.0f, 0.1f) : 0;
  s.used = time;
  // not looked at yet
  if (s.now < 0) return 0;
  s.now += std::clamp(s.goal - s.now, -passed * 3, passed * 3);
  return s.now;
}

Lamps LampsNow(zCCamera& camera) {
  Watch watch("lamps");
  Lamps l{};
  l.light[0] = g_set.lamps;
  l.light[1] = g_set.bounce;
  if (g_set.lamps <= 0 || !ogame || !ogame->GetGameWorld()) return l;
  const zMAT4 m = Seen(camera);
  // the place of the camera: the matrix turns and moves the world in front of it
  zVEC3 eye;
  for (int j = 0; j < 3; j++) eye[j] = -(m[0][j] * m[0][3] + m[1][j] * m[1][3] + m[2][j] * m[2][3]);
  zTBBox3D box;
  for (int j = 0; j < 3; j++) { box.mins[j] = eye[j] - 2200; box.maxs[j] = eye[j] + 2200; }
  zCBspTree& tree = ogame->GetGameWorld()->bspTree;
  if (!tree.bspRoot) return l;

  // flame: there is something that burns or shines. Many lights of the game only make a room brighter and have no source
  struct Near { float weight; zVEC3 at; float range; Rgb color; zVEC3 where; bool flame; zVEC3 source; float size, off; };
  static std::vector<Near> list;
  list.clear();
  static std::vector<zCVobLight*> lights;
  lights.clear();
  CollectLights(tree.bspRoot, box, lights);
  std::sort(lights.begin(), lights.end());
  lights.erase(std::unique(lights.begin(), lights.end()), lights.end());
  for (zCVobLight* light : lights) {
    const zCVobLightData& d = light->lightData;
    if (!d.isTurnedOn || d.range < 50) continue;
    // very large lights are not lamps but the mood of a whole room
    const float strong = d.range > 1500 ? 0.4f : 1.0f;
    // the lamps of the game are almost pure red. Real flames are golden. Other colors, like those of spells, stay
    Rgb c = { d.lightColor.r * strong, d.lightColor.g * strong, d.lightColor.b * strong };
    if (c.r > c.b * 3) { c.g = std::max(c.g, c.r * 0.50f); c.b = std::max(c.b, c.r * 0.17f); }
    const zVEC3 p = light->GetPositionWorld();
    list.push_back({ 0, p, std::min(d.range, 1500.0f), c, p, false, p, 0, 1e9f });
  }

  const size_t known = list.size();
  static zCArray<zCVob*> found;
  found.EmptyList();
  tree.bspRoot->CollectVobsInBBox3D(found, box);
  const float seconds = (GetTickCount64() % 3600000) / 1000.0f;
  for (int i = 0; i < found.GetNum(); i++) {
    const float range = FlameRange(found[i]);
    zVEC3 at = found[i]->GetPositionWorld();
    // the nearest flame, or the particles of a spell, are the source of a light. Smoke is not
    if (range > 0 || IsMagic(found[i])) {
      const zVEC3 tip(at[0], at[1] + (range > 700 ? 45 : range > 300 ? 30 : range > 0 ? 8 : 0), at[2]);
      Near* best = nullptr;
      // a flame always comes before other particles
      float off = 200.0f * 200.0f;
      const float later = range > 0 ? 0.0f : 1e6f;
      for (size_t k = 0; k < known; k++) {
        const float x = list[k].at[0] - tip[0], y = list[k].at[1] - tip[1], z = list[k].at[2] - tip[2], d = x * x + y * y + z * z;
        if (d < off && d + later < list[k].off) { off = d; best = &list[k]; }
      }
      if (best) { best->off = off + later; best->source = tip; best->size = range > 0 ? range : -400; }
    }
    if (range <= 0) continue;
    // one fire is made of several things, and some have a light of their own
    bool twice = false;
    for (size_t k = 0; k < list.size() && !twice; k++) {
      const float x = list[k].at[0] - at[0], y = list[k].at[1] - at[1], z = list[k].at[2] - at[2];
      twice = x * x + y * y + z * z < (k < known ? 200.0f * 200.0f : 130.0f * 130.0f);
      if (twice && k < known) list[k].flame = true;
      // the light of the game for a large fire often reaches only three meters
      if (twice && k < known && list[k].range < range) {
        list[k].range = range;
        list[k].color = { std::max(list[k].color.r, 1.0f) * 2.2f, std::max(list[k].color.g * 2.2f, 210.0f), std::max(list[k].color.b * 2.2f, 60.0f) };
      }
    }
    if (twice) continue;
    const float own = at[0] * 0.013f + at[2] * 0.017f;
    const float flicker = 0.86f + 0.08f * sinf(seconds * 9.1f + own) + 0.06f * sinf(seconds * 15.7f + own * 2.3f);
    // the light comes from the flames, not from the ground below
    at[1] += range > 700 ? 45 : 10;
    list.push_back({ 0, at, range, { 400 * flicker, 215 * flicker, 85 * flicker }, at, false, at, range, 0 });
  }

  // Lights of torches change their color all the time, and flames have no particles for moments, or when nobody looks at them. What a lamp is
  // must not change with that: where a flame has been seen, there is one for as long as the light is on
  struct Hearth { zVEC3 source; float size; ULONGLONG seen; };
  static std::unordered_map<unsigned long long, Hearth> hearths;
  const ULONGLONG moment = GetTickCount64();
  if (hearths.size() > 600) hearths.clear();
  for (Near& n : list) {
    unsigned long long key = 0;
    for (int j = 0; j < 3; j++) key = key << 21 | ((unsigned long long)(long long)floorf(n.at[j] / 50 + 0.5f) & 0x1FFFFF);
    const auto known_ = hearths.find(key);
    if (n.size > 0) hearths[key] = { n.source, n.size, moment };
    else if (known_ != hearths.end() && moment - known_->second.seen < 120000) { n.source = known_->second.source; n.size = known_->second.size; }
    const bool warm = n.color.r > n.color.b * 1.55f && n.color.r > n.color.g;
    // no glitter of magic around a torch
    if (warm && n.size < 0) n.size = 0;
    if (n.size <= 0 && !warm) continue;
    const float l = std::max(n.color.r * 0.30f + n.color.g * 0.59f + n.color.b * 0.11f, 60.0f);
    n.color = { l * 1.48f, l * 0.93f, l * 0.40f };
    if (n.size > 0) n.flame = true;
  }
  for (Near& n : list) {
    const zVEC3 p = n.at;
    n.where = p;
    // strong colors belong to spells and fires. Pale ones are the light of nowhere
    const float most = std::max({ n.color.r, n.color.g, n.color.b, 1.0f }), least = std::min({ n.color.r, n.color.g, n.color.b });
    n.flame |= least < most * 0.45f;
    for (int j = 0; j < 3; j++) n.at[j] = m[j][0] * p[0] + m[j][1] * p[1] + m[j][2] * p[2] + m[j][3];
    const float away = sqrtf(n.at[0] * n.at[0] + n.at[1] * n.at[1] + n.at[2] * n.at[2]);
    // behind the camera nothing of it can be seen
    n.weight = n.at[2] < -n.range ? 1e9f : away - n.range * 0.5f;
  }
  const size_t count = std::min<size_t>(list.size(), 12);
  std::partial_sort(list.begin(), list.begin() + count, list.end(), [](const Near& a, const Near& b) { return a.weight < b.weight; });
  for (size_t i = 0; i < count; i++) {
    const Near& n = list[i];
    // the rest of them is behind the camera or too far away
    if (n.weight >= 2100) break;
    l.light[2] = (float)(i + 1);
    for (int j = 0; j < 3; j++) l.place[i][j] = n.at[j];
    l.place[i][3] = n.range;
    for (int j = 0; j < 3; j++) l.source[i][j] = m[j][0] * n.source[0] + m[j][1] * n.source[1] + m[j][2] * n.source[2] + m[j][3];
    l.source[i][3] = n.size;
    // the last ones fade, so that none of them jumps in or out
    float fade = 0.0022f * std::clamp((2100 - n.weight) / 700, 0.0f, 1.0f);
    // every fire flickers in its own way, and its light moves a little, so that the shadows dance
    if (n.flame && n.color.r > n.color.b * 2) {
      const float s = (GetTickCount64() % 3600000) / 1000.0f, own = n.where[0] * 0.013f + n.where[2] * 0.017f;
      fade *= 0.90f + 0.09f * sinf(s * 7.3f + own) * sinf(s * 3.1f + own * 1.7f) + 0.07f * sinf(s * 13.9f + own * 2.9f);
      l.place[i][0] += 3.5f * sinf(s * 5.7f + own * 1.3f) + 1.5f * sinf(s * 12.1f + own);
      l.place[i][1] += 2.5f * sinf(s * 6.9f + own * 2.1f);
      l.place[i][2] += 3.5f * sinf(s * 4.9f + own * 0.7f);
    }
    l.color[i][0] = n.color.r * fade;
    l.color[i][1] = n.color.g * fade;
    l.color[i][2] = n.color.b * fade;
    l.color[i][3] = g_set.glowAir > 0 || g_set.bounce > 0 ? Visible(n.where, eye) * (n.flame ? 1 : -1) : 0;
  }
  // fires that throw shadows come first, so that the shader knows where they are
  l.light[3] = 0;
  for (int i = 0; i < (int)l.light[2] && l.light[3] < 3; i++) {
    if (l.color[i][3] <= 0.02f || l.color[i][0] <= l.color[i][2] * 2 || l.color[i][0] <= 0.05f || l.place[i][3] <= 350) continue;
    const int to = (int)l.light[3]++;
    std::swap(l.place[i], l.place[to]);
    std::swap(l.color[i], l.color[to]);
    std::swap(l.source[i], l.source[to]);
  }
  // the same place in the list of the sparks for as long as a lamp is near
  struct Kept { long long key = 0; bool used = false; };
  static Kept kept[12];
  for (Kept& k : kept) k.used = false;
  long long keys[12] = {};
  const int many = (int)l.light[2];
  for (int i = 0; i < many; i++) {
    // where the flame is in the world: the camera must not count
    float w[3];
    for (int j = 0; j < 3; j++) w[j] = eye[j] + m[0][j] * l.source[i][0] + m[1][j] * l.source[i][1] + m[2][j] * l.source[i][2];
    keys[i] = ((long long)floorf(w[0] / 60 + 0.5f) & 0xFFFFF) << 40 | ((long long)floorf(w[1] / 60 + 0.5f) & 0xFFFFF) << 20 | ((long long)floorf(w[2] / 60 + 0.5f) & 0xFFFFF);
    l.slot[i] = -1;
    for (int k = 0; k < 12; k++) if (!kept[k].used && kept[k].key == keys[i]) { kept[k].used = true; l.slot[i] = k; break; }
  }
  for (int i = 0; i < many; i++) for (int k = 0; k < 12 && l.slot[i] < 0; k++) if (!kept[k].used) { kept[k] = { keys[i], true }; l.slot[i] = k; }
  static const bool test = GetEnvironmentVariableA("ZVISUALS_TEST", nullptr, 0) > 0;
  static int calls = 0;
  if (test && ++calls % 140 == 100) {
    Log("TEST lamps: %d known to the game, %d flames without a light", (int)known, (int)(list.size() - known));
    for (size_t i = 0; i < std::min<size_t>(count, 5); i++) Log("TEST   range %.0f color %.0f %.0f %.0f, %.0f away", list[i].range, list[i].color.r, list[i].color.g, list[i].color.b, list[i].weight + list[i].range * 0.5f);
  }
  return l;
}

// ================================================================ the sky, the weather and the talk
// goes to a goal in a number of seconds
struct Slow {
  float now = 0;
  float To(float goal, float seconds, float passed) { now += std::clamp(goal - now, -passed / seconds, passed / seconds); return now; }
};

static float g_open = 1;
float SunOpen() { return g_open; }
Place PlaceNow(zCCamera& camera) {
  static ULONGLONG before = 0;
  static Slow roofed, wet, talk;
  const ULONGLONG time = GetTickCount64();
  // twice in one picture is no problem: the second time nothing has passed
  const float passed = std::min((time - before) / 1000.0f, 0.5f);
  before = time;

  Place r{};
  const zMAT4 m = Seen(camera);
  for (int k = 0; k < 3; k++) {
    for (int j = 0; j < 3; j++) r.world[k][j] = m[j][k];
    r.world[k][3] = -(m[0][k] * m[0][3] + m[1][k] * m[1][3] + m[2][k] * m[2][3]);
  }
  // how far the fog of the game reaches
  float nearest = 0, farthest = 0;
  int falloff = 0;
  if (zrenderer) zrenderer->GetFogRange(nearest, farthest, falloff);
  if (farthest <= nearest + 100) { nearest = 1e6f; farthest = 2e6f; }
  r.sea[1] = nearest;
  r.sea[2] = farthest;
  r.above[3] = (time % 3600000) / 1000.0f;
  oCNpc* player = oCNpc::player;
  const float open = 1 - roofed.To(player && player->GetSectorNameVobIsIn() ? 1.0f : 0.0f, 1.5f, passed);
  g_open = open;
  auto* sky = Sky();
  if (!sky) return r;
  // not the color of the hour (masterState): scripts, zones and the weather change it before it is used
  const zCOLOR fog = sky->resultFogColor;
  r.above[0] = fog.r / 255.0f;
  r.above[1] = fog.g / 255.0f;
  r.above[2] = fog.b / 255.0f;
  if (Post_HasClouds()) PaleFog(r.above);

  // In a world with a sky the range of the weather counts. What the renderer says may be the fog of a house that has just been drawn
  if (sky->resultFogFar > sky->resultFogNear + 100) { r.sea[1] = sky->resultFogNear; r.sea[2] = sky->resultFogFar; }

  // a wet ground needs a minute of rain, and four minutes to dry
  static const bool dry = GetEnvironmentVariableA("ZVISUALS_DRY", nullptr, 0) > 0;
  const float rain = dry ? 0 : std::clamp(sky->rainFX.outdoorRainFXWeight, 0.0f, 1.0f);
  const float soaked = wet.To(rain > 0.1f ? 1.0f : 0.0f, rain > 0.1f ? 60.0f : 240.0f, passed);
  r.weather[1] = g_set.wet * soaked * open;

  // from four to nine in the morning, most of it at six. The day of the sky begins at noon
  const float hour = fmodf(sky->masterTime * 24 + 12, 24.0f);
  const float morning = hour < 6 ? std::clamp((hour - 4) / 2, 0.0f, 1.0f) : std::clamp((9 - hour) / 3, 0.0f, 1.0f);
  r.weather[0] = IsDark(sky) ? 0 : g_set.mist * open * std::max(morning, 0.35f * soaked * (1 - rain));
  if (player) r.weather[3] = player->bbox3D.mins[1];

  // somebody talks to the player
  auto& info = oCInformationManager::GetInformationManager();
  bool talks = !info.HasFinished() && info.Npc && player;
  if (talks) {
    // only when they can be seen: some talks show something else
    const zVEC3 p = info.Npc->GetPositionWorld();
    const float x = m[0][0] * p[0] + m[0][1] * p[1] + m[0][2] * p[2] + m[0][3], z = m[2][0] * p[0] + m[2][1] * p[1] + m[2][2] * p[2] + m[2][3];
    talks = z > 40 && z < 1500 && fabsf(x) < z * 1.2f + 40;
  }
  static float distance = 0;
  if (talks) {
    float far_ = 0;
    for (zCVob* v : { (zCVob*)info.Npc, (zCVob*)player }) {
      const zVEC3 p = v->GetPositionWorld();
      far_ = std::max(far_, m[2][0] * p[0] + m[2][1] * p[1] + m[2][2] * p[2] + m[2][3]);
    }
    distance = std::max(far_, 150.0f);
  }
  const float soft = talk.To(talks ? 1.0f : 0.0f, 0.6f, passed) * std::min(g_set.talk, 1.0f);
  // from far away to right behind them
  if (soft > 0.01f) r.weather[2] = distance / soft;
  r.sea[0] = g_set.water;
  r.sea[3] = Scene_Sea();
  r.clouds[0] = Post_HasClouds() && !IsDark(sky) ? std::min(g_set.clouds, 1.0f) : 0;
  r.clouds[1] = rain;
  // the wind blows harder when it rains
  static double blown = 0;
  blown = fmod(blown + passed * (0.010 + 0.016 * rain), 4096.0);
  r.clouds[2] = (float)blown;
  r.clouds[3] = g_sunLight;

  // lightning: one flash or two, now and then in heavy rain
  static float wait = 12, flash = 0;
  static int again = 0;
  if (rain > 0.6f) wait -= passed;
  if (wait <= 0) {
    flash = 1;
    again = again > 0 ? again - 1 : rand() % 2;
    wait = again > 0 ? 0.15f : 14.0f + rand() % 35;
  }
  flash = std::max(0.0f, flash - passed * 3.5f);
  r.rain[0] = r.clouds[0] * flash * flash;
  r.rain[1] = r.clouds[0] * open * std::min(g_sunLight * 1.2f, 1.0f) * (1 - 0.8f * rain);
  r.rain[2] = open * rain;
  r.rain[3] = open;
  // for tests: ZVISUALS_WET = wet ground, ZVISUALS_TALK = somebody talks three meters away
  static const bool testWet = GetEnvironmentVariableA("ZVISUALS_WET", nullptr, 0) > 0, testTalk = GetEnvironmentVariableA("ZVISUALS_TALK", nullptr, 0) > 0;
  if (testWet) { r.weather[1] = g_set.wet; r.rain[2] = 1; r.clouds[1] = 1; }
  if (testTalk) r.weather[2] = 300;
  return r;
}

} // namespace ENGINE
