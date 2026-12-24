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

} // namespace Gothic_II_Addon
