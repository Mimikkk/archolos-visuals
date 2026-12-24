// The light outdoors. The engine lights everything there with a table of 256 colors: how much light a place gets -> which color it has at
// this time of the day (zCSkyControler_Outdoor::CalcPolyLightCLUT). In the middle of the night its brightest color is 40 / 60 / 210: red
// and green are almost gone, and what is in the shade is black. The fog is 5 / 5 / 20, so nothing stands out against the distance either.
//
// Here the table gets a cool moonlight that keeps the colors of things apart and lifts the shadows, and the fog gets a little light.

#include <Windows.h>
#include <Union/Hook.h>
#include <ZenGin/zGothicAPI.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include "Visuals.h"

namespace Gothic_II_Addon {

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
static auto Hook_CalcTable = Union::CreateHook((void*)0x005E93C0, &CalcTable_h, Union::HookType::Hook_Detours);
void __fastcall CalcTable_h(zCSkyControler_Outdoor* sky, void* edx, const zVEC3& dark, const zVEC3& light) {
  Hook_CalcTable(sky, edx, dark, light);
  // places that the story wants to be dark
  if (sky->m_bDarkSky) return;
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
static auto Hook_Interpolate = Union::CreateHook((void*)0x005E8C20, &Interpolate_h, Union::HookType::Hook_Detours);
void __fastcall Interpolate_h(zCSkyControler_Outdoor* sky, void* edx) {
  Hook_Interpolate(sky, edx);
  g_night = sky->m_bDarkSky ? 0 : Night(sky->masterState.polyColor) * g_set.night;
  if (sky->m_bDarkSky) return;
  const float night = g_night;
  if (night <= 0) return;
  zVEC3& fog = sky->masterState.fogColor;
  const float target[3] = { kFog.r, kFog.g, kFog.b };
  for (int i = 0; i < 3; i++) fog[i] = std::max(fog[i], fog[i] + (target[i] - fog[i]) * std::min(night, 1.5f));
}

// ================================================================ where the sun is, as in zCSkyControler_Outdoor::RenderPlanets (0x005E7830)
float g_sunWay[3] = {};
Sun SunNow(zCCamera& camera, float halfWidth, float halfHeight) {
  Sun s{};
  auto* sky = zCSkyControler::s_activeSkyControler ? zDYNAMIC_CAST<zCSkyControler_Outdoor>(zCSkyControler::s_activeSkyControler) : nullptr;
  if (!sky || sky->m_bDarkSky) return s;
  float best = 0;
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
    // above the horizon
    const float up = std::clamp((at[1] + 0.06f) / 0.14f, 0.0f, 1.0f), strong = up * (i == 0 ? 1.0f : 0.40f);
    if (strong <= best) continue;
    best = strong;
    for (int j = 0; j < 3; j++) g_sunWay[j] = at[j];
    const zMAT4& m = camera.camMatrix;
    for (int j = 0; j < 3; j++) s.way[j] = m[j][0] * at[0] + m[j][1] * at[1] + m[j][2] * at[2];
    // low = red gold, high = almost white, the moon = pale blue
    const float high = std::clamp(at[1] / 0.55f, 0.0f, 1.0f);
    const Rgb color = i == 0 ? Mix({ 1.0f, 0.52f, 0.22f }, { 1.0f, 0.93f, 0.78f }, sqrtf(high)) : Rgb{ 0.55f, 0.68f, 1.0f };
    s.color[0] = color.r; s.color[1] = color.g; s.color[2] = color.b;
    // the air is thickest for a low sun
    s.air = strong * (i == 0 ? 1.0f - 0.55f * high : 0.6f);
    s.rays = strong;
  }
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

// ================================================================ torches, fires, spells: the lights that the game itself knows
Lamps LampsNow(zCCamera& camera) {
  Lamps l{};
  l.light[0] = g_set.lamps;
  l.light[1] = g_set.bounce;
  if (g_set.lamps <= 0 || !ogame || !ogame->GetGameWorld()) return l;
  const zMAT4& m = camera.camMatrix;
  // the place of the camera: the matrix turns and moves the world in front of it
  zVEC3 eye;
  for (int j = 0; j < 3; j++) eye[j] = -(m[0][j] * m[0][3] + m[1][j] * m[1][3] + m[2][j] * m[2][3]);
  zTBBox3D box;
  for (int j = 0; j < 3; j++) { box.mins[j] = eye[j] - 1800; box.maxs[j] = eye[j] + 1800; }
  static zCArray<zCVob*> found;
  found.EmptyList();
  zCBspTree& tree = ogame->GetGameWorld()->bspTree;
  if (!tree.bspRoot) return l;
  tree.bspRoot->CollectVobsInBBox3D(found, box);
  struct Near { float weight; zCVobLight* light; float at[3]; };
  static std::vector<Near> list;
  list.clear();
  for (int i = 0; i < found.GetNum(); i++) {
    if (found[i]->_GetClassDef() != zCVobLight::classDef) continue;
    auto* light = (zCVobLight*)found[i];
    const zCVobLightData& d = light->lightData;
    if (!d.isTurnedOn || d.range < 50) continue;
    const zVEC3 p = light->GetPositionWorld();
    Near n{ 0, light, {} };
    for (int j = 0; j < 3; j++) n.at[j] = m[j][0] * p[0] + m[j][1] * p[1] + m[j][2] * p[2] + m[j][3];
    const float away = sqrtf(n.at[0] * n.at[0] + n.at[1] * n.at[1] + n.at[2] * n.at[2]);
    // nothing of it can be seen
    if (n.at[2] < -d.range || away > 2600 + d.range) continue;
    n.weight = away - d.range * 0.5f;
    list.push_back(n);
  }
  const size_t count = std::min<size_t>(list.size(), 12);
  std::partial_sort(list.begin(), list.begin() + count, list.end(), [](const Near& a, const Near& b) { return a.weight < b.weight; });
  for (size_t i = 0; i < count; i++) {
    const zCVobLightData& d = list[i].light->lightData;
    for (int j = 0; j < 3; j++) l.place[i][j] = list[i].at[j];
    // very large lights are not lamps but the mood of a whole room
    l.place[i][3] = std::min(d.range, 1500.0f);
    // the last ones fade, so that none of them jumps in or out
    const float fade = 0.0022f * std::clamp((2200 - list[i].weight) / 700, 0.0f, 1.0f) * (d.range > 1500 ? 0.4f : 1.0f);
    l.color[i][0] = d.lightColor.r * fade;
    l.color[i][1] = d.lightColor.g * fade;
    l.color[i][2] = d.lightColor.b * fade;
  }
  return l;
}

// ================================================================ the sky, the weather and the talk
// goes to a goal in a number of seconds
struct Slow {
  float now = 0;
  float To(float goal, float seconds, float passed) { now += std::clamp(goal - now, -passed / seconds, passed / seconds); return now; }
};

Place PlaceNow(zCCamera& camera) {
  static ULONGLONG before = 0;
  static Slow roofed, wet, talk;
  const ULONGLONG time = GetTickCount64();
  // twice in one picture is no problem: the second time nothing has passed
  const float passed = std::min((time - before) / 1000.0f, 0.5f);
  before = time;

  Place r{};
  const zMAT4& m = camera.camMatrix;
  for (int k = 0; k < 3; k++) {
    for (int j = 0; j < 3; j++) r.world[k][j] = m[j][k];
    r.world[k][3] = -(m[0][k] * m[0][3] + m[1][k] * m[1][3] + m[2][k] * m[2][3]);
  }
  r.above[3] = (time % 3600000) / 1000.0f;
  oCNpc* player = oCNpc::player;
  const float open = 1 - roofed.To(player && player->GetSectorNameVobIsIn() ? 1.0f : 0.0f, 1.5f, passed);
  auto* sky = zCSkyControler::s_activeSkyControler ? zDYNAMIC_CAST<zCSkyControler_Outdoor>(zCSkyControler::s_activeSkyControler) : nullptr;
  if (!sky) return r;
  for (int i = 0; i < 3; i++) r.above[i] = std::clamp(sky->masterState.fogColor[i] / 255, 0.0f, 1.0f);

  // a wet ground needs a minute of rain, and four minutes to dry
  const float rain = std::clamp(sky->rainFX.outdoorRainFXWeight, 0.0f, 1.0f);
  const float soaked = wet.To(rain > 0.1f ? 1.0f : 0.0f, rain > 0.1f ? 60.0f : 240.0f, passed);
  r.weather[1] = g_set.wet * soaked * open;

  // from four to nine in the morning, most of it at six. The day of the sky begins at noon
  const float hour = fmodf(sky->masterTime * 24 + 12, 24.0f);
  const float morning = hour < 6 ? std::clamp((hour - 4) / 2, 0.0f, 1.0f) : std::clamp((9 - hour) / 3, 0.0f, 1.0f);
  r.weather[0] = sky->m_bDarkSky ? 0 : g_set.mist * open * std::max(morning, 0.35f * soaked * (1 - rain));
  if (player) r.weather[3] = player->bbox3D.mins[1];

  // somebody talks to the player
  auto& info = oCInformationManager::GetInformationManager();
  const bool talks = !info.HasFinished() && info.Npc && player;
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
  return r;
}

} // namespace Gothic_II_Addon
