#pragma once
// Verze pluginu, posouvani not "driv / pozdeji" a tlacitka k tomu (klavesa, volant nebo jiny ovladac)
#include <windows.h>
#include "input.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
static const int VERZE = 43; // cislo verze na strance pluginu, zvysit s kazdou vydanou verzi
static const int BUILD = 26; // zvysit jen kdyz se zmeni to, co si hry posilaji (jina cisla = varovani, ze ma kazdy jinou verzi)
#pragma pack(push, 1)
struct InfoMsg { int build, step; float lead; }; // nove polozky jen na konec, starsi verze pak ctou zacatek
#pragma pack(pop)

// Ridic pocita stisky, spolujezdec podle rozdilu posouva predstih not. Ztracena zprava nevadi, dalsi nese stejny soucet.
class Tune {
  std::mutex mx; int step = 0, base = 0; bool seen = false; float lead = 5, peerLead = 0; int peerBuild = 0; double first = -1, last = -1, shown = -9, infoAt = -9, calm = -9; bool down[2] = { true, true };
  static float Fit(float v) { return v < 1 ? 1.f : v > 10 ? 10.f : v; }
public:
  Bind early = Bind::Parse("k33"), later = Bind::Parse("k34"), ready; int role = 0;
  void Start(int r, float l) { std::lock_guard<std::mutex> g(mx); role = r; step = base = 0; seen = false; lead = Fit(l); peerLead = 0; peerBuild = 0; first = last = shown = infoAt = calm = -9; down[0] = down[1] = true; }
  void NewPeer() { std::lock_guard<std::mutex> g(mx); seen = false; peerBuild = 0; first = -9; }
  void Heard(double now) { std::lock_guard<std::mutex> g(mx); if (first < 0 || now - last > 3) first = now; last = now; }
  InfoMsg Out() { std::lock_guard<std::mutex> g(mx); return { BUILD, step, lead }; }
  void Receive(const InfoMsg& m, double now) { std::lock_guard<std::mutex> g(mx); peerBuild = m.build; infoAt = now; if (std::isfinite(m.lead)) peerLead = Fit(m.lead); if (role != 2) return; if (!seen) { seen = true; base = m.step; return; } int d = m.step - base; base = m.step; if (d) { if (d > 18) d = 18; if (d < -18) d = -18; lead = Fit(lead + d * .5f); shown = now; } }
  // Kazdy snimek; vraci true, kdyz se zmenil predstih u spolujezdce. Mimo jizdu (ride = false, treba v pauze) patri tlacitka nabidce,
  // a ani to, kterym hrac z nabidky odesel, se nepocita: chvili se ceka a pak se musi nejdriv pustit.
  bool Tick(double now, bool e, bool l, bool ride = true) { std::lock_guard<std::mutex> g(mx); if (!ride) calm = now; if (now - calm < .3) down[0] = down[1] = true; int d = (e && !down[0] ? 1 : 0) - (l && !down[1] ? 1 : 0); if (now - calm >= .3) { down[0] = e; down[1] = l; } if (d) { if (role == 1 && now - infoAt < 3) { step += d; shown = now; } else if (role == 2) { lead = Fit(lead + d * .5f); shown = now; } } if (role != 2 || lead == told) return false; told = lead; return true; }
  float told = -1;
  float Lead() { std::lock_guard<std::mutex> g(mx); return lead; }
  // Kratke potvrzeni na obrazovce: ridic vidi hodnotu, kterou mu spolujezdec opravdu vratil
  bool Shown(double now, float& v) { std::lock_guard<std::mutex> g(mx); v = role == 1 ? peerLead : lead; return now - shown < 2.5 && now - shown > (role == 1 ? .15 : 0) && v > 0; }
  // 0 v poradku nebo nevim, 1 kamarad ma starsi verzi, 2 kamarad ma novejsi
  int Version(double now) { std::lock_guard<std::mutex> g(mx); if (first < 0 || now - last > 3) return 0; if (peerBuild > BUILD) return 2; if (peerBuild == BUILD) return 0; return peerBuild || now - first > 4 ? 1 : 0; }
};
