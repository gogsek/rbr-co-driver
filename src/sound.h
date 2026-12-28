#pragma once
// Zvuk motoru podle ridice. NGP posila prehravaci FMOD v kazdem kroku zpravu s otackami, plynem a stupnem; tesne pred odeslanim se v ni u spolujezdce
// vymeni hodnoty za ty, ktere ve stejnem miste dostal prehravac u ridice. Do hodnot auta ve hre se nezapisuje nic.
#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>
#pragma pack(push, 1)
struct SoundMsg { int stage; int v[15]; float race; }; // zprava NGP +0x48 az +0x80
#pragma pack(pop)
class Sound {
  enum { THR = 0, GEAR = 2, FIRE = 3, RPM = 4 }; // poradi ve v[]; FIRE a GEAR jsou cela cisla
  std::mutex mx; SoundMsg in{}, mine{}; std::vector<SoundMsg> past; double at = -1, blendAt = -1; float cur[15]{}; bool fresh = false, haveMine = false; BYTE* site = 0; int old = 0; typedef void(__fastcall* Fn)(char*, int); Fn orig = 0;
  static Sound*& Me() { static Sound* s = 0; return s; }
  static void __fastcall Stub(char* m, int e) { Sound* s = Me(); Fn f = s ? s->orig : 0; if (s) s->Step(m); if (f) f(m, e); }
  static bool Whole(int i) { return i == GEAR || i == FIRE; }
  static double Wall() { LARGE_INTEGER a, b; QueryPerformanceCounter(&a); QueryPerformanceFrequency(&b); return (double)a.QuadPart / b.QuadPart; }
  static void Put(BYTE* p, int v) { DWORD o; if (!VirtualProtect(p, 4, PAGE_EXECUTE_READWRITE, &o)) return; memcpy(p, &v, 4); VirtualProtect(p, 4, o, &o); FlushInstructionCache(GetCurrentProcess(), p, 4); }
public:
  bool on = true; std::atomic<int> role{ 0 }, stage{ 0 }, steps{ 0 }, swapped{ 0 }; std::atomic<bool> sameCar{ false }; std::atomic<double> play{ -1 }; double (*clock)() = &Sound::Wall; float lo = 1e9f, hi = 0;
  ~Sound() { Detach(); }
  void Clear() { std::lock_guard<std::mutex> l(mx); at = blendAt = -1; fresh = haveMine = false; past.clear(); play = -1; }
  void Push(const SoundMsg& m, double now) { SoundMsg v = m; for (int i = 0; i < 15; i++) if (!Whole(i)) { float f; memcpy(&f, &v.v[i], 4); if (!std::isfinite(f) || fabsf(f) > 30000) return; } if (v.v[GEAR] < 0 || v.v[GEAR] > 7) return; if (!std::isfinite(v.race)) return; std::lock_guard<std::mutex> l(mx); if (!past.empty() && (v.race < past.back().race || v.stage != past.back().stage)) past.clear(); past.push_back(v); if (past.size() > 200) past.erase(past.begin(), past.begin() + 100); in = v; at = now; }
  bool Mine(SoundMsg& m) { std::lock_guard<std::mutex> l(mx); if (!haveMine) return false; haveMine = false; m = mine; return true; }
  // Jedna zprava pro prehravac. Hodnoty dobihaji plynule, at mezi zpravami ze site neni slyset schody.
  void Step(char* m) { double now = clock(); std::lock_guard<std::mutex> l(mx); steps++; int* p = (int*)(m + 0x48);
    if (role == 1) { mine.stage = stage; memcpy(mine.v, p, 60); haveMine = true; return; }
    if (role != 2 || !on || !sameCar || at < 0 || now - at > 1.5 || in.stage != stage || stage <= 0) { fresh = false; return; }
    SoundMsg q = in; double T = play; if (T >= 0) for (size_t i = past.size(); i-- > 0;) { q = past[i]; if (q.race <= T) { if (i + 1 < past.size() && past[i + 1].race > q.race) { float u = (float)((T - q.race) / (past[i + 1].race - q.race)); for (int n = 0; n < 15; n++) if (!Whole(n)) { float a, b; memcpy(&a, &q.v[n], 4); memcpy(&b, &past[i + 1].v[n], 4); a += (b - a) * u; memcpy(&q.v[n], &a, 4); } } break; } }
    float k = !fresh ? 1.f : (float)(1 - exp(-(now - blendAt) / .02)); if (k < 0) k = 0; blendAt = now; fresh = true;
    for (int i = 0; i < 15; i++) { if (Whole(i)) { p[i] = q.v[i]; continue; } float t; memcpy(&t, &q.v[i], 4); cur[i] += (t - cur[i]) * k; memcpy(p + i, &cur[i], 4); }
    if (cur[RPM] < lo) lo = cur[RPM]; if (cur[RPM] > hi) hi = cur[RPM]; swapped++; }
  // Najde v NGP misto, kde je zprava hotova a predava se prehravaci. Kdyz nesedi presne jednou (jina verze), necha vse byt.
  bool Attach(BYTE* t, size_t n) { if (site) return true; static const BYTE a[] = { 0xF3, 0x0F, 0x11, 0x4E, 0x5C, 0xC7, 0x86, 0x84, 0, 0, 0, 0, 0, 0, 0, 0xC7, 0x46, 0x3C, 5, 0, 0, 0, 0xE8 }; BYTE* hit = 0; if (!t || n < 0x400) return false;
    for (size_t i = 0x300; i + sizeof a + 4 <= n; i++) if (t[i] == 0xF3 && !memcmp(t + i, a, sizeof a)) { if (hit) return false; hit = t + i; } if (!hit) return false;
    auto has = [&](const BYTE* q, size_t k) { for (BYTE* p = hit - 0x2A0; p + k <= hit; p++) if (!memcmp(p, q, k)) return true; return false; }; static const BYTE thr[] = { 0xF3, 0x0F, 0x11, 0x46, 0x48 }, rpm[] = { 0xF3, 0x0F, 0x11, 0x46, 0x58 }, gear[] = { 0x89, 0x46, 0x50 }; if (!has(thr, 5) || !has(rpm, 5) || !has(gear, 3)) return false;
    BYTE* r = hit + sizeof a; memcpy(&old, r, 4); BYTE* to = r + 4 + old; if (to < t || to >= t + n) return false; orig = (Fn)to; Me() = this; site = r; Put(r, (int)((BYTE*)&Stub - (r + 4))); return true; }
  bool AttachNgp() { HMODULE h = GetModuleHandleA("NGP.dll"); if (!h) return false; __try { BYTE* b = (BYTE*)h; auto* nt = (IMAGE_NT_HEADERS32*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); auto* s = IMAGE_FIRST_SECTION(nt); for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) if (!memcmp(s[i].Name, ".text", 6)) return Attach(b + s[i].VirtualAddress, s[i].Misc.VirtualSize); } __except (EXCEPTION_EXECUTE_HANDLER) {} return false; }
  void Detach() { role = 0; if (site) { Put(site, old); site = 0; } }
  bool Attached() const { return site != 0; }
};
