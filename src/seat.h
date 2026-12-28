#pragma once
// 3D sedadlo: vede auto podle prijatych/zaznamenanych snimku. Jedina cast, ktera zapisuje do pameti hry.
#include <vector>
#include <cmath>
#include <thread>
#include <atomic>
#include <mutex>
#include "overlay.h"
#include "notes.h"
#include "lobby.h"
#include "pad.h"
#include "tune.h"
#include "sound.h"
#include "vibe.h"
struct Frame { double t; float p[3], q[4], v[3]; };
#pragma pack(push, 1)
struct Pose { int mode, stage; float race, toEnd, p[3], q[4], v[3]; }; // co posila ridic
#pragma pack(pop)
struct Quat { static void ToMat(const float* q, float* m) { float x = q[0], y = q[1], z = q[2], w = q[3];
  m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y + z * w); m[2] = 2 * (x * z - y * w); m[3] = 2 * (x * y - z * w); m[4] = 1 - 2 * (x * x + z * z); m[5] = 2 * (y * z + x * w); m[6] = 2 * (x * z + y * w); m[7] = 2 * (y * z - x * w); m[8] = 1 - 2 * (x * x + y * y); } };

// Casy v CSV jsou hrube (15 ms), proto se dopocitaji z drahy a rychlosti
static std::vector<Frame> LoadRide(const char* path) {
  std::vector<Frame> r; FILE* f = fopen(path, "r"); if (!f) return r; static char line[4096]; double lastRace = 0;
  while (fgets(line, sizeof line, f)) {
    double c[63]; int n = 0; char* p = line; while (n < 63) { char* e; c[n] = strtod(p, &e); if (e == p) break; n++; p = *e == ';' ? e + 1 : e; } if (n < 55 || c[4] <= 0) continue;
    if (!r.empty() && c[4] < lastRace) break; // jen prvni jizda
    Frame a; for (int i = 0; i < 4; i++) a.q[i] = (float)c[7 + i]; for (int i = 0; i < 3; i++) { a.p[i] = (float)c[23 + i]; a.v[i] = (float)c[27 + i]; }
    if (r.empty()) a.t = 0; else { const Frame& b = r.back(); double d = 0, s = 0; for (int i = 0; i < 3; i++) { double x = a.p[i] - b.p[i], v = (a.v[i] + b.v[i]) / 2; d += x * x; s += v * v; } d = sqrt(d); s = sqrt(s); double dt = s > 3 ? d / s : c[4] - lastRace; if (dt < .001) { lastRace = c[4]; continue; } if (dt > .5) dt = .5; a.t = b.t + dt; }
    lastRace = c[4]; r.push_back(a);
  }
  fclose(f); for (int pass = 0; pass < 2; pass++) { std::vector<Frame> c = r; for (size_t i = 1; i + 1 < r.size(); i++) { float n = 0; for (int k = 0; k < 4; k++) { float q = c[i].q[k] * 2; for (size_t j : { i - 1, i + 1 }) { float d = 0; for (int e = 0; e < 4; e++) d += c[i].q[e] * c[j].q[e]; q += d < 0 ? -c[j].q[k] : c[j].q[k]; } r[i].q[k] = q; n += q * q; } n = sqrtf(n); for (int k = 0; k < 4; k++) r[i].q[k] /= n; } } return r; // vyhlazene natoceni
}
// Plynuly prubeh mezi dvema snimky (Hermite pro polohu, nlerp pro natoceni)
static bool Sample(const std::vector<Frame>& r, double t, size_t& i, Frame& o) {
  if (r.size() < 2 || t >= r.back().t) return false; if (i + 1 >= r.size() || r[i].t > t) i = 0; while (r[i + 1].t <= t) i++;
  const Frame &a = r[i], &b = r[i + 1]; double h = b.t - a.t, u = (t - a.t) / h, u2 = u * u, u3 = u2 * u; o.t = t; float dot = 0; for (int k = 0; k < 4; k++) dot += a.q[k] * b.q[k];
  for (int k = 0; k < 3; k++) { o.p[k] = (float)((2 * u3 - 3 * u2 + 1) * a.p[k] + (u3 - 2 * u2 + u) * h * a.v[k] + (3 * u2 - 2 * u3) * b.p[k] + (u3 - u2) * h * b.v[k]); o.v[k] = (float)(a.v[k] + (b.v[k] - a.v[k]) * u); }
  float n = 0; for (int k = 0; k < 4; k++) { o.q[k] = (float)(a.q[k] * (1 - u) + (dot < 0 ? -b.q[k] : b.q[k]) * u); n += o.q[k] * o.q[k]; } n = sqrtf(n); for (int k = 0; k < 4; k++) o.q[k] /= n; return true;
}

// Snimky od ridice. Sit je nekdy posle pozde a najednou, proto se prehravaji s rezervou, ktera se prizpusobi spojeni.
class Follow {
  std::vector<Frame> f; Pose last{}; double extra = 0, pushed = 0; int same = 0; double heard = -1, T = 0, pace = 1, own = 0, need = .05, top[5]{}, seenAt = -1, keep = -1; long long topSec[5]{}; size_t idx = 0; bool synced = false; std::mutex mx;
  // Cas jizdy proti hodinam u nejrychlejsich zprav za poslednich 5 s: podle nej se pozna, o kolik se ktera zprava opozdila
  double Best(double now) const { double b = -1e18; for (int i = 0; i < 5; i++) if (topSec[i] && (long long)now - topSec[i] < 5) b = max(b, top[i]); return b; }
  void Forget() { memset(topSec, 0, sizeof topSec); seenAt = -1; }
public:
  enum { MAXMS = 1200, KEEP = 60 }; // KEEP: jak dlouho (s) po vypadku zustane velka rezerva, dalsi vypadek pak neni videt
  int resets = 0, stalls = 0; double longest = 0, most = 0; std::atomic<double> play{ -1 }, behind{ 0 };
  void Clear() { std::lock_guard<std::mutex> l(mx); f.clear(); heard = -1; synced = false; idx = 0; extra = 0; same = 0; Forget(); play = -1; behind = 0; }
  void NewRide() { std::lock_guard<std::mutex> l(mx); stalls = 0; longest = most = 0; }
  double Delay() const { return need + .03; }
  void Push(const Pose& p, double now) {
    for (int i = 0; i < 3; i++) if (!std::isfinite(p.p[i]) || !std::isfinite(p.v[i]) || fabsf(p.p[i]) > 1e5f || fabsf(p.v[i]) > 200) return; float n = 0; for (float q : p.q) n += q * q; if (!(fabsf(n - 1) < .05f) || !std::isfinite(p.race) || !std::isfinite(p.toEnd)) { if (p.mode == 1) return; }
    std::lock_guard<std::mutex> l(mx); if (p.stage != last.stage || p.race < last.race - .5f) { f.clear(); synced = false; idx = 0; resets++; extra = 0; same = 0; Forget(); } double geo = 0; bool moved = p.race > last.race, froze = p.race > 0 && p.race == last.race && !f.empty(); last = p; heard = now; if (p.mode != 1) { Forget(); return; }
    // Za cilem se ridicovi zastavi stopky, ale auto jede dal. Cas snimku se pak dopocita z drahy a rychlosti.
    if (!f.empty()) { const Frame& b = f.back(); double d = 0, s = 0; for (int i = 0; i < 3; i++) { double x = p.p[i] - b.p[i], v = (p.v[i] + b.v[i]) / 2; d += x * x; s += v * v; } d = sqrt(d); s = sqrt(s);
      if (froze) { if (d < .005 || (++same < 2 && p.toEnd > 30)) return; double gap = max(.001, now - pushed), dt = s > .3 ? d / s : gap; if (dt > 1.5) dt = min(gap, 1.5); extra = b.t + max(.001, dt) - p.race; moved = true; }
      else { same = 0; double dt = s > 3 ? d / s : 0; geo = dt; if (moved && p.toEnd < 30 && dt < 1.5 && dt > (p.race + extra - b.t) * 1.5 + .004) extra = b.t + dt - p.race; } } // prvni snimek za cilem: stopky uz stoji na case cile, poloha je dal
    double at = p.race + extra;
    // Hra pocita pohyb soubezne s kreslenim: poloha uz nekdy patri dalsimu kroku, i kdyz stopky jeste ne. Cas snimku proto urci hlavne draha a rychlost, stopky ho jen drzi na miste.
    if (geo > 0 && moved && !froze) { double was = f.back().t, raw = at - was; if (raw < .1 && fabs(geo - raw) < .03) at = was + geo + (raw - geo) * .1; }
    if (p.race > 0 && moved) { if (seenAt >= 0) { double gap = now - seenAt; if (gap > .1) stalls++; longest = max(longest, gap); double c = at - now; long long s = (long long)now + 1; int k = (int)(s % 5); if (topSec[k] != s) { topSec[k] = s; top[k] = c; } else top[k] = max(top[k], c); double late = max(0.0, Best(now + 1) - c) + (froze ? min(gap, .1) : 0); if (late > need * .8) keep = now + KEEP; if (late > need) need = min(late, MAXMS / 1000.); else if (now > keep) need += (max(late, .03) - need) * min(1.0, gap / 25); most = max(most, need); } seenAt = now; }
    Frame a; a.t = at; memcpy(a.p, p.p, 12); memcpy(a.q, p.q, 16); memcpy(a.v, p.v, 12); if (!f.empty() && a.t <= f.back().t) { if (a.t == f.back().t) f.back() = a; return; }
    pushed = now; f.push_back(a); if (f.size() > 1200) { f.erase(f.begin(), f.begin() + 600); idx = 0; }
  }
  bool Last(Pose& p, double now) { std::lock_guard<std::mutex> l(mx); if (heard < 0) return false; p = last; return now - heard < 3; }
  // Vraci 0 = nic neni, 1 = jede, 2 = drzi misto (ridic stoji, pauza nebo vypadek)
  // Cas jizdy nikdy neskace: kdyz data dojdou, auto plynule zpomali, a pak rezervu dozene o par procent rychleji.
  int Get(double now, double race, Frame& o) {
    std::lock_guard<std::mutex> l(mx); if (f.empty()) return 0; const double EXTRA = .25; double end = f.back().t, dt = race - own, b = Best(now + 1); own = race; bool runs = last.mode == 1; double want = !runs ? end : min(end + EXTRA, b > -1e17 ? now + b - Delay() : end - Delay()), rate = 1;
    if (!synced || dt < 0 || dt > .5 || fabs(want - T) > 1.5) { T = want; synced = true; pace = 1; } else { double e = want - T, lim = fabs(e) > .6 ? .3 : .12; rate = 1 + max(-lim, min(lim, e * 1.5)); double over = T - end; if (over > 0) rate = min(rate, 1.0) * max(0.0, 1 - over / EXTRA); pace += max(-dt * 4, min(dt * 2.5, rate - pace)); if (over > EXTRA * .9) pace = min(pace, rate); rate = pace; T += dt * rate; }
    if (T < f.front().t) T = f.front().t; if (!runs) T = min(T, end); play = T; behind = max(0.0, now + (b > -1e17 ? b : T - now) - T);
    if (T < end && Sample(f, T, idx, o)) { for (float& v : o.v) v *= (float)rate; return 1; }
    o = f.back(); double over = T - end; if (runs && over < EXTRA * .98 && now - heard < 1) { for (int k = 0; k < 3; k++) { o.p[k] += o.v[k] * (float)over; o.v[k] *= (float)rate; } return 1; } for (int k = 0; k < 3; k++) { o.p[k] += o.v[k] * (float)max(0.0, over); o.v[k] = 0; } return 2;
  }
};

class Seat {
  typedef HRESULT(__stdcall* EndScene)(void*); static Seat*& Me() { static Seat* s = 0; return s; } static EndScene& Orig() { static EndScene e = 0; return e; }
  void** slot = 0; std::vector<Frame> ride; size_t idx = 0; double t = 0, lastRace = 0; FILE* log = 0; char* camDone = 0; bool started = false;
  struct Hit { char* at; float x; int rel; }; std::thread scan; std::atomic<bool> scanning{ false }; std::atomic<int> foundN{ -1 }; Hit found[40]{}; bool foundOut = false; int camN = 0, rewrites = 0, wrong = 0;
  typedef HRESULT(__stdcall* PresentFn)(void*, const RECT*, const RECT*, HWND, const void*); static PresentFn& OrigP() { static PresentFn e = 0; return e; }
  int how = 0, howLogged = -1; bool wants = false, drawn = false; double howAt = 0; // how: 1 bezne, 2 tesne pred zobrazenim, 3 nejde
  bool Paint(IDirect3DDevice9* d, bool late) { wants = false; drawn = false; bool ok = true; if (!late) { showNote = false; if (on || live == 2) Notebook(); } bool hold = !late && LayerMod(); if (showNote) { wants = true; ok = !hold && paper.Draw(d, late); } if (live && !lobby.board.Title().empty()) { wants = true; ok = !hold && lobby.board.Draw(d, lobby.mode != 3 ? 0 : clock() - pageAt < .3 ? 1 : 2, late) && ok; } drawn = ok && wants; return drawn; }
  static HRESULT __stdcall HookP(void* d, const RECT* a, const RECT* b, HWND w, const void* r) {
    Seat* s = Me(); if (s && (s->on || s->live)) { IDirect3DDevice9* v = (IDirect3DDevice9*)d; if (s->wants) { if (s->drawn) s->how = 1; else if (LayerMod()) s->how = DrawLayer(v, Orig(), [&] { return s->Paint(v, true); }) ? 4 : 3; else s->how = DrawLate(v, Orig(), [&] { return s->Paint(v, true); }) ? 2 : 3; double n = s->clock();
      if (s->how != s->howLogged && n - s->howAt > .5) { s->howLogged = s->how; s->howAt = n; char t[260]; DescribeGfx(v, t, sizeof t, s->how == 1 ? "bezne" : s->how == 2 ? "pred zobrazenim" : s->how == 4 ? "do vrstvy" : "NEJDE"); s->lobby.Event(n, t); } } }
    return OrigP()(d, a, b, w, r); }
  // Zacatek snimku: rekne ukazatelum, ci hodnoty maji ukazat
  static EndScene& OrigB() { static EndScene e = 0; return e; }
  static HRESULT __stdcall HookB(void* d) { Seat* s = Me(); Inputs i; if (s) s->pad.Use(s->live == 2 && s->pad.show && s->pad.At(i, s->clock(), s->follow.play) ? &i : 0); return OrigB()(d); }
  static HRESULT __stdcall Hook(void* d) { Seat* s = Me(); if (s && s->live) s->Extras(); if (s) s->Wheel(); if (s && s->live == 2) { Pose p; s->lobby.gone = s->follow.Last(p, s->clock()) && p.mode == 1 && p.race > 0 && p.stage == TrackNow(); } if (s && s->live) s->lobby.Tick(s->clock(), s->keyDown && s->keyDown()); if (s && s->on) s->Tick(); else if (s && s->live) s->LiveTick(); if (s && (s->on || s->live)) s->Paint((IDirect3DDevice9*)d, false); return Orig()(d); }
  static bool SetSlot(void** at, void* v) { DWORD o; if (!VirtualProtect(at, 4, PAGE_READWRITE, &o)) return false; InterlockedExchangePointer(at, v); VirtualProtect(at, 4, o, &o); return true; }
  static void** FindSlot() { __try { char* a = *(char**)0x007EA990; if (!a) return 0; a = *(char**)(a + 0x28); if (!a) return 0; a = *(char**)(a + 0xF4); return a ? *(void***)a + 42 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
  static int State(float* race, float* toEnd) { __try { char* gm = *(char**)0x007EAC48; char* ci = *(char**)0x0165FC68; if (!gm) return -1; int m = *(int*)(gm + 0x728); if (m != 1) return m; if (!ci) return -1; *race = *(float*)(ci + 0x140); *toEnd = *(float*)(ci + 0x28); return m; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
  // Znacky cile (22) a konce zkousky (24) oznaci jako uz projete. Hra je pak preskoci: auto cilem projede, ale zadny cas nevznikne.
  static bool SkipFinish() { __try { char* a = *(char**)0x007EABA8; a = a ? *(char**)(a + 0x10) : 0; if (!a) return false; int n = *(int*)(a + 0x20); struct N { int id; unsigned flags; float d; }* p = *(N**)(a + 0x24); if (!p || n < 2 || n > 20000) return false; bool fin = false; for (int i = n - 1; i >= 0; i--) if (p[i].id == 22 || p[i].id == 24) { p[i].flags |= 0x80000000u; if (p[i].id == 22) { if (!(p[i].d > 100)) return false; fin = true; } } return fin; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
  static int Finished() { __try { char* ci = *(char**)0x0165FC68; return ci ? *(int*)(ci + 0x2C4) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
  // Polohu nepresazuje: upravi rychlost tak, aby auto k cili dojelo plynule. Jen pri velke odchylce ho posadi primo.
  static bool Write(const Frame& f, float* before, float* off) { __try { char* mv = *(char**)0x008EF660; if (!mv) return false; float m[9], v[3], d[3], e = 0, along = 0, go = sqrtf(Dot(f.v, f.v)); Quat::ToMat(f.q, m); memcpy(before, mv + 0x140, 12);
      // Podel jizdy se odchylka dorovnava mirneji: z vetsi casti je to jen o krok jina poloha, ne skutecna chyba
      for (int k = 0; k < 3; k++) { d[k] = f.p[k] - before[k]; e += d[k] * d[k]; if (go > 3) along += d[k] * f.v[k] / go; } { float most = max(.6f, go * .03f); along = max(-most, min(most, along)); } for (int k = 0; k < 3; k++) v[k] = f.v[k] + d[k] * 8 - (go > 3 ? along * 6.5f * f.v[k] / go : 0); *off = sqrtf(e); if (!(*off < 1.5f)) { memcpy(mv + 0x140, f.p, 12); memcpy(v, f.v, 12); }
      memcpy(mv + 0x100, f.q, 16); memcpy(mv + 0x110, m, 36); memset(mv + 0x190, 0, 12); memcpy(mv + 0x1C0, v, 12); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
  static float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
  // Kamera je ulozena jako 3 kolme jednotkove vektory + poloha + zorny uhel + blizka rovina. Kabina ma polohu mimo stred auta.
  struct CamPos { int off; float x, y, z; bool side; };
  static int FindCams(char* c, CamPos* o, int max) { int n = 0; __try { for (int a = 0; a + 56 <= 0x1000 && n < max; a += 4) { float* v = (float*)(c + a); bool ok = true; for (int i = 0; i < 3 && ok; i++) ok = fabsf(Dot(v + 3 * i, v + 3 * i) - 1) < .002f && fabsf(Dot(v + 3 * i, v + 3 * ((i + 1) % 3))) < .002f;
      if (!ok || !(v[12] > 20 && v[12] < 150) || !(v[13] > 0 && v[13] < 1) || fabsf(v[9]) > 1.5f || fabsf(v[10]) > 4 || fabsf(v[11]) > 3) continue; o[n++] = { a, v[9], v[10], v[11], fabsf(v[9]) > .1f && fabsf(v[9]) < .8f }; } } __except (EXCEPTION_EXECUTE_HANDLER) {} return n; }
  // Drzi sedadlo na druhe strane; vraci, kolikrat hodnotu mezitim nekdo prepsal
  static int HoldCams(char* c, const CamPos* o, int n, bool mirror) { int back = 0; __try { for (int i = 0; i < n; i++) if (o[i].side) { float* x = (float*)(c + o[i].off + 36); float want = mirror ? -o[i].x : o[i].x, other = -want; if (*x == other) { back++; *x = want; } } } __except (EXCEPTION_EXECUTE_HANDLER) {} return back; }
  // Kde kamera vuci autu opravdu je
  static int CamLocal(char* c, float* l) { __try { char* mv = *(char**)0x008EF660; if (!mv) return -1; float d[3]; for (int k = 0; k < 3; k++) d[k] = *(float*)(c + 0xF0 + 4 * k) - *(float*)(mv + 0x140 + 4 * k); for (int k = 0; k < 3; k++) l[k] = Dot(d, (float*)(mv + 0x110 + 12 * k)); return *(int*)c; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
  // Kdyz se kamera nepresune, najde v pameti dalsi kopie jeji polohy (jen cte a zapise do zaznamu)
  static bool Match(const float* v, const CamPos& p) { __try { return fabsf(fabsf(v[0]) - fabsf(p.x)) < 1e-4f && ((fabsf(v[1] - p.y) < 1e-4f && fabsf(v[2] - p.z) < 1e-4f) || (fabsf(v[1] - p.z) < 1e-4f && fabsf(v[2] - p.y) < 1e-4f)); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
  static size_t ScanBlock(char* a, size_t n, const CamPos& p) { __try { for (size_t i = 0; i + 12 <= n; i += 4) if (fabsf(*(float*)(a + i)) > .1f && Match((float*)(a + i), p)) return i; } __except (EXCEPTION_EXECUTE_HANDLER) {} return (size_t)-1; }
  void Scan(CamPos p, char* cam) { MEMORY_BASIC_INFORMATION m; int hits = 0; for (char* a = (char*)0x10000; hits < 40 && scanning && VirtualQuery(a, &m, sizeof m); ) { char* e = (char*)m.BaseAddress + m.RegionSize; if (m.State == MEM_COMMIT && (m.Protect == PAGE_READWRITE || m.Protect == PAGE_EXECUTE_READWRITE)) for (char* b = a; hits < 40; ) { size_t i = ScanBlock(b, e - b, p); if (i == (size_t)-1) break; found[hits++] = { b + i, *(float*)(b + i), (int)(b + i - cam) }; b += i + 4; } if (e <= a) break; a = e; } foundN = hits; }
  CamPos cams[16]{};
  void Release() { if (camDone && Cam() == camDone) HoldCams(camDone, cams, camN, false); camDone = 0; }
  static char* Cam() { __try { char* ci = *(char**)0x0165FC68; char* a = ci ? *(char**)(ci + 0x758) : 0; return a ? *(char**)(a + 0x10) : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
  void Side(float* loc, int& type) {
    char* c = Cam(); if (c && c != camDone) { camDone = c; camN = FindCams(c, cams, 16); if (log) for (int i = 0; i < camN; i++) fprintf(log, "kamera;0x%X;%.4f;%.4f;%.4f\n", cams[i].off, cams[i].x, cams[i].y, cams[i].z); }
    if (c) rewrites += HoldCams(c, cams, camN, true);
    type = c ? CamLocal(c, loc) : -1;
    if (type == 5) { for (int i = 0; i < camN; i++) if (cams[i].side && loc[0] * cams[i].x > 0) { if (++wrong == 120 && !scan.joinable()) { scanning = true; scan = std::thread(&Seat::Scan, this, cams[i], c); } break; } }
    if (foundN >= 0 && !foundOut) { foundOut = true; if (log) for (int i = 0; i < foundN; i++) fprintf(log, "nalez;%p;%.4f;%d\n", found[i].at, found[i].x, found[i].rel); }
  }
  static bool ReadPose(Pose& o) { __try { char* mv = *(char**)0x008EF660; char* ext = *(char**)0x00893634; if (!mv || !ext) return false; o.stage = *(int*)(ext + 0x14); memcpy(o.p, mv + 0x140, 12); memcpy(o.q, mv + 0x100, 16); memcpy(o.v, mv + 0x1C0, 12); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
  static bool Where(int* mode, int* track, float* toEnd, float* speed, float* race) { __try { char* gm = *(char**)0x007EAC48; char* ci = *(char**)0x0165FC68; char* ext = *(char**)0x00893634; if (!gm || !ci || !ext) return false; int m = *(int*)(gm + 0x728); if (m != 1 && m != 2) return false; *mode = m; *track = *(int*)(ext + 0x14); *toEnd = *(float*)(ci + 0x28); *speed = *(float*)(ci + 0x0C); *race = *(float*)(ci + 0x140); return *toEnd == *toEnd && *speed == *speed; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
  static int TrackNow() { __try { char* ext = *(char**)0x00893634; return ext ? *(int*)(ext + 0x14) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
  // Sila do volantu = nasobitel z nastaveni hry x sila z rizeni. Spolujezdec neridi, takze se mu nasobitel behem jizdy vynuluje.
  // Cte ho hra, NGP i RBRControls. Mimo jizdu (i v pauze) se hned vraci, aby se nula nikdy neulozila do profilu.
  float wheelWas = -1; bool wheelTold = false;
  static bool Strength(float* was, bool mute) { __try { float* f = (float*)0x01660ED8; if (mute) { if (*f > 0 && *f <= 10) { *was = *f; *f = 0; return true; } } else if (*was > 0) { if (*f == 0) *f = *was; *was = -1; return true; } return false; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
  void Wheel() { bool quiet = live == 2 && !wheelOn && !lobby.solo && GameMode() == 1; if (Strength(&wheelWas, quiet) && quiet && !wheelTold) { wheelTold = true; lobby.Event(clock(), "sila ve volantu spolujezdce vypnuta"); }
    bool still = live == 2 && !vibeOn && !lobby.solo && GameMode() == 1; vibe.Set(still); if (!still && Vibe::Cut()) { char t[80]; sprintf(t, "vibrace ovladace spolujezdce zastaveny: %d", Vibe::Cut().exchange(0)); lobby.Event(clock(), t); } }
  static int GameMode() { __try { char* gm = *(char**)0x007EAC48; return gm ? *(int*)(gm + 0x728) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
  bool showNote = false;
  double inputAt = 0, soundAt = 0;
  // Verze, posun not a zvuk: kazdy snimek pred ceduli
  void Extras() { double now = clock(); bool ride = GameMode() == 1; if (tune.Tick(now, ride && input.Down(tune.early), ride && input.Down(tune.later), ride)) { paper.lead = tune.Lead(); paper.calls.lead = paper.lead; if (onLead) onLead(sendScore, paper.lead); } float v; lobby.tuned = tune.Shown(now, v) ? v : 0; lobby.version = tune.Version(now);
    int m, t; float e, sp, race; bool here = Where(&m, &t, &e, &sp, &race); sound.stage = here && m == 1 ? t : 0; if (live == 2) { LobbyMsg h, me = lobby.Out(); sound.play = follow.play.load(); sound.sameCar = sound.on && lobby.Peer(h, now) && h.rsf == me.rsf && h.track == t; } if (live == 1 && here && m == 1 && sendSound && now - soundAt > .02) { SoundMsg q; if (sound.Mine(q)) { soundAt = now; q.race = race; sendSound(sendTo, q); } }
    if (here && live == 2 && !soundTold && sound.swapped > 500) { soundTold = true; char b[100]; sprintf(b, "zvuk motoru podle ridice: %d zprav, otacky %.0f az %.0f", sound.swapped.load(), sound.lo, sound.hi); lobby.Event(now, b); } }
  bool soundTold = false;
  void Notebook() {
    int m, t; float e, v, race; if (!paper.calls.mode) return; if (!Where(&m, &t, &e, &v, &race)) { if (inStage) EndStage(); return; } if (!inStage) { inStage = true; paper.track = -1; keyWas = true; noteAt = clock(); } paper.SetTrack(t); double now = clock(), dt = now - noteAt; noteAt = now;
    bool k = keyDown && keyDown(), press; if (m != 1) calm = now; press = pressed = k && !keyWas && now - calm > .3; keyWas = k; float pos = paper.finish - e; if (race > 0 && fabsf(v) > 3) paper.calls.started = true; paper.calls.behind = live == 2 ? min(Follow::MAXMS / 1000., follow.behind.load()) : 0; if (m == 1 && paper.have && !paper.Over(pos) && !(live && lobby.peerPaused)) paper.calls.Update(paper.notes, pos, v, dt, press); paper.Render(pos); showNote = true; }
  void EndStage() { if (!inStage) return; inStage = false; const Calls& c = paper.calls; int n = 0; for (int x : c.cnt) n += x; if (c.mode == Calls::WRC && n && onScore) onScore(sendScore, paper.track, c); }
  bool inStage = false, keyWas = false, pressed = false; double noteAt = 0, calm = -9;
  static bool Moved(const Pose& a, const Pose& b) { float d = 0; for (int k = 0; k < 3; k++) d += (a.p[k] - b.p[k]) * (a.p[k] - b.p[k]); return d > 1e-4f; }
  void LiveTick() {
    float race = 0, toEnd = 0; int m = State(&race, &toEnd); double now = clock(); Pose p{}; p.mode = m; p.race = race; p.toEnd = toEnd;
    if (live == 1) { if (Inputs i; m == 1 && sendIn && now - inputAt > .025 && Pad::Read(i)) { inputAt = now; sendIn(sendTo, i); } if (m == 1 ? ReadPose(p) && (race != sentRace || now - sentAt > .05 || (race > 0 && now - sentAt > .006 && Moved(p, sent))) : now - sentAt > .1) { if (m != 1) { int st = sent.stage; float r = sent.race; p = sent; p.mode = m; p.stage = st; p.race = r; memset(p.v, 0, 12); } sent = p; sentRace = race; sentAt = now; if (send) send(sendTo, p); } return; }
    if (m != 1) { if (m != 2) { Release(); held = crossed = false; if (started) { started = false; LiveLog(false); } status = "spust stejnou zkousku jako ridic"; } return; }
    float loc[3]{}; int type = -1; Side(loc, type); Pose me{}, him{}; if (!ReadPose(me)) return;
    if (!follow.Last(him, now)) { if (!started) { status = "cekam na ridice"; return; } } else if (him.stage != me.stage) { status = "ridic ma jinou trat"; return; }
    if (race <= 0) { status = "pripraveno"; return; } if (!started) { started = true; LiveLog(true); }
    Frame o; int g = follow.Get(now, race, o); if (!g) { status = "cekam na ridice"; return; } status = g == 1 ? "jedes s ridicem" : "ridic stoji nebo vypadlo spojeni";
    bool skip = SkipFinish(); if ((!skip && toEnd < 30) || held) { if (!held) { held = true; hold = o; memset(hold.v, 0, 12); lobby.Event(now, "cil nejde preskocit, auto stoji pred nim"); } o = hold; status = "ridic je v cili"; } // bez preskoceni cilem neprojede, at nevznikne cas
    if (skip && toEnd < 0 && !crossed) { crossed = true; char t[90]; sprintf(t, "projeti cilem bez casu, hra hlasi cil: %d", Finished()); lobby.Event(now, t); }
    float before[3], off = 0; if (!Write(o, before, &off)) return;
    if (log && race != lastRace && logged < 200000) { logged++; fprintf(log, "%.4f;%.4f;%.4f;%d;%.4f;%d;%.3f;%.3f\n", now, race, follow.play.load(), g, off, type, loc[0], follow.Delay()); } lastRace = race;
  }
  void LiveLog(bool open) { if (log) { fprintf(log, "konec;prepsano %d\n", rewrites); if (logged > 100) { netN = follow.stalls; netLong = follow.longest * 1000; netMost = follow.most * 1000; char b[240]; int got = 0, lost = 0; if (netStat) netStat(sendScore, got, lost); sprintf(b, "Spojeni v posledni jizde: %d vypadku, nejdelsi %.0f ms, rezerva az %.0f ms, zprav %d, ztraceno %d", netN, netLong, netMost, got, lost); lobby.Event(clock(), b); } fclose(log); log = 0; } if (open && *livePath) { log = fopen(livePath, "w"); logged = 0; follow.NewRide(); if (log) fprintf(log, "hodiny;cas_ja;cas_ridic;stav;odchylka;kamera;sedadlo;rezerva\n"); } }
  static double Wall() { LARGE_INTEGER a, b; QueryPerformanceCounter(&a); QueryPerformanceFrequency(&b); return (double)a.QuadPart / b.QuadPart; }
  Pose sent{}; double sentAt = 0; float sentRace = -1; Frame hold{}; bool held = false, crossed = false; int logged = 0; char livePath[MAX_PATH]{}; void (*send)(void*, const Pose&) = 0; void* sendTo = 0;
  const char* Attach() { if (!slot) { void** s = FindSlot(); if (!s) return "Nenasel jsem kresleni hry."; Orig() = (EndScene)*s; Me() = this; if (!SetSlot(s, (void*)&Hook)) return "Nejde se napojit na hru."; slot = s; void** p = s - 42 + 17; if (*p) { OrigP() = (PresentFn)*p; SetSlot(p, (void*)&HookP); } p = s - 1; if (*p) { OrigB() = (EndScene)*p; SetSlot(p, (void*)&HookB); } } return ""; }
  void Tick() {
    float race = 0, toEnd = 0; int m = State(&race, &toEnd);
    if (m != 1) { if (m != 2) { if (started) Finish("jizda ukoncena"); else camDone = 0; } return; }
    float loc[3]{}; int type = -1; Side(loc, type);
    if (race <= 0) return; double dt = started ? race - lastRace : 0; if (started && dt < 0) { Finish("nova jizda"); return; } started = true; lastRace = race; t = race; // cas fyziky, ne hodiny pocitace
    if (toEnd < 300) { Finish("stop pred cilem"); return; } // nikdy nedojet do cile, at nevznikne cas
    Frame o; float before[3], off = 0; if (!Sample(ride, t, idx, o)) { Finish("konec zaznamu"); return; } if (!Write(o, before, &off)) { Finish("chyba zapisu"); return; }
    if (log) fprintf(log, "%.4f;%.4f;%.3f;%.3f;%.3f;%.4f;%.4f;%.4f;%.4f;%d;%.3f;%.3f;%.3f\n", t, dt, o.p[0], o.p[1], o.p[2], before[0], before[1], before[2], off, type, loc[0], loc[1], loc[2]);
  }
  void Finish(const char* why) { EndStage(); Release(); status = why; on = false; scanning = false; if (scan.joinable()) scan.join(); if (log) { fprintf(log, "konec;%s;%.2f;prepsano %d\n", why, t, rewrites); fclose(log); log = 0; } }
public:
  bool wheelOn = false, vibeOn = false; double pageAt = -9; Vibe vibe; Paper paper; Lobby lobby; Pad pad; Tune tune; Sound sound; Input input; int netN = -1; double netLong = 0, netMost = 0; void (*sendSound)(void*, const SoundMsg&) = 0; void (*onLead)(void*, float) = 0; void (*netStat)(void*, int&, int&) = 0; void (*sendIn)(void*, const Inputs&) = 0; bool (*keyDown)() = 0; void (*onScore)(void*, int, const Calls&) = 0; void* sendScore = 0; std::atomic<bool> on{ false }; const char* status = ""; std::atomic<int> live{ 0 }; Follow follow; double (*clock)() = &Seat::Wall;
  // role 1 = ridic (jen cte a posila), 2 = spolujezdec (auto jede podle ridice)
  const char* Live(int role, void (*fn)(void*, const Pose&), void* to, const char* path) { Stop(); if (const char* e = Attach(); *e) return e; send = fn; sendTo = to; strcpy(livePath, path); follow.Clear(); pad.Clear(); inputAt = 0; started = held = false; camDone = 0; rewrites = wrong = 0; foundN = -1; foundOut = false; sentRace = -1; sentAt = 0; status = role == 1 ? "posilam svou jizdu" : "spust stejnou zkousku jako ridic"; lobby.key = paper.key; lobby.Start(role, lobbyPath); if (role == 2 && pad.show) lobby.Event(clock(), pad.AttachHud() ? "ukazatele ridice pripojeny" : "ukazatele ridice NEJDOU, jina verze RBRHUD"); if (role == 2 && !vibeOn) lobby.Event(clock(), vibe.Attach(GetModuleHandleA("RBRControls.dll")) ? "vibrace ovladace pripojeny" : "vibrace ovladace NEJDOU, jiny RBRControls"); tune.Start(role, paper.lead); tune.told = tune.Lead(); sound.Clear(); soundTold = wheelTold = false; sound.steps = sound.swapped = 0; sound.lo = 1e9f; sound.hi = 0; sound.sameCar = false; if (sound.on) { bool ok = sound.AttachNgp(); if (ok) sound.role = role; lobby.Event(clock(), ok ? "zvuk motoru pripojen" : "zvuk motoru NEJDE, jina verze NGP"); } live = role; return ""; }
  char lobbyPath[MAX_PATH]{};
  void LiveOff() { if (!live) return; live = 0; Wheel(); vibe.Detach(); pad.Detach(); sound.Detach(); lobby.Stop(); EndStage(); Release(); LiveLog(false); started = false; status = ""; }
  const char* Start(const char* csv, const char* out) {
    ride = LoadRide(csv); if (ride.size() < 20) return "Nemam zaznam jizdy.";
    if (live) return "Nejdriv se odpoj."; if (const char* e = Attach(); *e) return e;
    log = fopen(out, "w"); idx = 0; t = 0; lastRace = 0; rewrites = wrong = 0; foundN = -1; foundOut = false; started = false; camDone = 0; status = "pripraveno, spust zkousku"; on = true; return "";
  }
  void Stop() { if (on) Finish("vypnuto"); }
  ~Seat() { on = false; live = 0; Wheel(); vibe.Detach(); scanning = false; if (scan.joinable()) scan.join(); pad.Detach(); sound.Detach(); if (slot && slot[-1] == (void*)&HookB) SetSlot(slot - 1, (void*)OrigB()); if (slot && slot[17 - 42] == (void*)&HookP) SetSlot(slot + 17 - 42, (void*)OrigP()); if (slot && *slot == (void*)&Hook) SetSlot(slot, (void*)Orig()); Me() = 0; if (log) fclose(log); }
};
