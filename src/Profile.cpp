#include <Windows.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include "Profile.h"
#include "Visuals.h"

namespace Gothic_II_Addon {

struct Mark { const char* name; IDirect3DQuery9* query; LONGLONG cpu; };
struct Picture { std::vector<Mark> marks; IDirect3DQuery9* frequency = nullptr; };
struct Sum { double cpu = 0, gpu = 0; int n = 0; };
static const int kLate = 5;
static Picture g_pictures[kLate];
static int g_now = 0, g_count = 0;
static IDirect3DDevice9* g_dev = nullptr;
static std::vector<std::string> g_order;
static std::map<std::string, Sum> g_sums;

bool Profile_On() { static const bool on = GetEnvironmentVariableA("ZVISUALS_PROFILE", nullptr, 0) > 0; return on; }
static LONGLONG Clock() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }

static void Clean(Picture& p) {
  for (Mark& m : p.marks) if (m.query) m.query->Release();
  p.marks.clear();
  if (p.frequency) { p.frequency->Release(); p.frequency = nullptr; }
}
void Profile_Drop() { for (Picture& p : g_pictures) Clean(p); g_dev = nullptr; }

static void Collect(Picture& p) {
  if (p.marks.size() < 2 || !p.frequency) return;
  UINT64 frequency = 0, before = 0;
  LARGE_INTEGER f;
  QueryPerformanceFrequency(&f);
  if (p.frequency->GetData(&frequency, 8, D3DGETDATA_FLUSH) != S_OK || !frequency) return;
  for (size_t i = 0; i < p.marks.size(); i++) {
    UINT64 t = 0;
    if (p.marks[i].query->GetData(&t, 8, D3DGETDATA_FLUSH) != S_OK) return;
    if (i) {
      Sum& s = g_sums[p.marks[i].name];
      if (!s.n) g_order.push_back(p.marks[i].name);
      s.gpu += (double)(t - before) / frequency * 1000;
      s.cpu += (double)(p.marks[i].cpu - p.marks[i - 1].cpu) / f.QuadPart * 1000;
      s.n++;
    }
    before = t;
  }
}

void Profile_Mark(const char* name) {
  if (!g_dev || !Profile_On()) return;
  Mark m{ name, nullptr, Clock() };
  if (FAILED(g_dev->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &m.query))) return;
  m.query->Issue(D3DISSUE_END);
  g_pictures[g_now].marks.push_back(m);
}

void Profile_Start(IDirect3DDevice9* device) {
  if (!Profile_On() || !device) return;
  if (g_dev) Profile_Mark("rest");
  g_dev = device;
  g_now = (g_now + 1) % kLate;
  Picture& p = g_pictures[g_now];
  Collect(p);
  Clean(p);
  if (SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ, &p.frequency))) p.frequency->Issue(D3DISSUE_END);
  Profile_Mark("start");
  if (++g_count % 1500) return;
  double cpu = 0, gpu = 0;
  int most = 1;
  for (auto& s : g_sums) most = std::max(most, s.second.n);
  for (const std::string& name : g_order) {
    const Sum& s = g_sums[name];
    Log("PROFILE %-14s cpu %6.3f ms  gpu %6.3f ms  (%d)", name.c_str(), s.cpu / most, s.gpu / most, s.n);
    cpu += s.cpu / most; gpu += s.gpu / most;
  }
  Log("PROFILE %-14s cpu %6.3f ms  gpu %6.3f ms", "ALL", cpu, gpu);
  g_sums.clear();
  g_order.clear();
}

} // namespace Gothic_II_Addon
