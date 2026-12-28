#pragma once
// Vstupy ridice u spolujezdce v puvodnich ukazatelich RBRHUD. Do pameti hry se nezapisuje nic (verze 23 to delala a rozbijela tim zvuk motoru):
// jen male cteci funkce ukazatelu dostanou misto dat vlastniho auta data ridice. Po odpojeni se vrati puvodni.
#include <windows.h>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>
#pragma pack(push, 1)
struct Inputs { int stage, gear; float throttle, brake, handbrake, steer, clutch, speed, rpm, race; }; // co posila ridic; gear 0 = R, 1 = N, 2 = prvni
#pragma pack(pop)

// Nastrcene struktury auta; 0 = ukazatele ctou vlastni auto
inline char* g_padMv = 0; inline char* g_padCi = 0;
// Ukazatele cekaji, ze se zmeni jen eax
__declspec(naked) inline void PadMv() { __asm { mov eax, g_padMv
  test eax, eax
  jnz done
  mov eax, 0x008EF660
  mov eax, [eax]
  done: ret } }
__declspec(naked) inline void PadCi() { __asm { mov eax, g_padCi
  test eax, eax
  jnz done
  mov eax, 0x0165FC68
  mov eax, [eax]
  done: ret } }

class Pad {
  std::mutex mx; Inputs in{}; std::vector<Inputs> past; double at = -1; char mv[0x900]{}, ci[0x200]{}, box[0x600]{};
  struct Site { BYTE* at; int old; }; std::vector<Site> sites;
  static float Unit(float v, float lo) { return !std::isfinite(v) ? 0 : v < lo ? lo : v > 1 ? 1 : v; }
  static int Rel(const BYTE* p) { int r; memcpy(&r, p, 4); return r; }
  static void Put(BYTE* p, int v) { DWORD o; if (!VirtualProtect(p, 4, PAGE_EXECUTE_READWRITE, &o)) return; memcpy(p, &v, 4); VirtualProtect(p, 4, o, &o); FlushInstructionCache(GetCurrentProcess(), p, 4); }
  // Co nasleduje za volanim: jen jednoducha cteni jedne hodnoty. Vraci druh 1..8 (plyn, brzda, rucni, rizeni, spojka, stupen, rychlost, otacky)
  static int Kind(const BYTE* n, bool move) {
    if (move) { const BYTE* o = n[0] == 0x8B && n[1] == 0x80 ? n + 2 : n[0] == 0xF3 && n[1] == 0x0F && n[2] == 0x10 && n[3] == 0x80 ? n + 4 : 0; if (o) { int v = Rel(o); if (v == 0x85C) return 1; if (v == 0x860) return 2; if (v == 0x864) return 3; if (v == 0x868) return 4; if (v == 0x86C) return 5; }
      if (n[0] == 0x83 && n[1] == 0xEE && n[2] == 0x80) n += 3; static const BYTE g[] = { 0x8B, 0x80, 0xB8, 4, 0, 0, 0x8B, 0x80, 0x4C, 5, 0, 0 }; return memcmp(n, g, 12) ? 0 : 6; }
    static const BYTE a[] = { 0xD9, 0xEE, 0xD9, 0x5D, 0xFC, 0xF3, 0x0F, 0x10, 0x4D, 0xFC, 0xF3, 0x0F, 0x10, 0x50 }; if (!memcmp(n, a, 14)) return n[14] == 0x0C ? 7 : n[14] == 0x10 ? 8 : 0;
    static const BYTE b[] = { 0x8B, 0x40, 0x10, 0x89, 0x86 }, c[] = { 0xF3, 0x0F, 0x10, 0x40, 0x10, 0xF3, 0x0F, 0x5E, 0x86 }; return !memcmp(n, b, 5) || !memcmp(n, c, 9) ? 8 : 0; }
public:
  bool show = true;
  ~Pad() { Detach(); }
  void Clear() { std::lock_guard<std::mutex> l(mx); at = -1; past.clear(); }
  void Push(const Inputs& i, double now) { Inputs v = i; v.throttle = Unit(v.throttle, 0); v.brake = Unit(v.brake, 0); v.handbrake = Unit(v.handbrake, 0); v.clutch = Unit(v.clutch, 0); v.steer = Unit(v.steer, -1); if (!std::isfinite(v.speed) || fabsf(v.speed) > 999) v.speed = 0; if (!std::isfinite(v.rpm) || v.rpm < 0 || v.rpm > 30000) v.rpm = 0; if (v.gear < 0 || v.gear > 7) v.gear = 1; if (!std::isfinite(v.race)) v.race = 0; std::lock_guard<std::mutex> l(mx); if (!past.empty() && (v.race < past.back().race || v.stage != past.back().stage)) past.clear(); past.push_back(v); if (past.size() > 200) past.erase(past.begin(), past.begin() + 100); in = v; at = now; }
  // Hodnoty k okamziku jizdy, ktery je prave videt; zaporny cas = nejnovejsi
  bool At(Inputs& o, double now, double race) { std::lock_guard<std::mutex> l(mx); if (at < 0 || now - at > 3) return false; o = in; if (race >= 0) for (size_t i = past.size(); i-- > 0;) { o = past[i]; if (o.race <= race) break; } return true; }
  bool Last(Inputs& o, double now) { std::lock_guard<std::mutex> l(mx); if (at < 0 || now - at > 3) return false; o = in; return true; }
  // Cte prave to, co ukazatele ridice
  static bool Read(Inputs& o) { __try { char* ext = *(char**)0x00893634; char* m = *(char**)0x008EF660; char* c = *(char**)0x0165FC68; if (!ext || !m || !c) return false; char* b = *(char**)(m + 0x4B8); o.stage = *(int*)(ext + 0x14); memcpy(&o.throttle, m + 0x85C, 20); o.gear = b ? *(int*)(b + 0x54C) : *(int*)(c + 0x170); o.speed = *(float*)(c + 0x0C); o.rpm = *(float*)(c + 0x10); o.race = *(float*)(c + 0x140); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
  size_t Sites() const { return sites.size(); }
  // Najde v kodu RBRHUD funkce "vrat adresu auta" a prepoji jejich volani tam, kde se cte jedna z nasich hodnot. Kdyz neco chybi (jina verze), necha vse byt.
  bool Attach(BYTE* t, size_t n) {
    if (!sites.empty()) return true; if (!t || n < 64) return false; std::vector<BYTE*> g[2]; const int want[2] = { 0x4EF660, 0x125FC68 };
    for (size_t i = 0; i + 12 <= n; i++) if (t[i] == 0xA1 && t[i + 5] == 0x8B && t[i + 6] == 0x80 && t[i + 11] == 0xC3) for (int k = 0; k < 2; k++) if (Rel(t + i + 7) == want[k]) g[k].push_back(t + i);
    size_t direct[2] = { g[0].size(), g[1].size() }; for (size_t i = 0; i + 5 <= n; i++) if (t[i] == 0xE9) { BYTE* to = t + i + 5 + Rel(t + i + 1); for (int k = 0; k < 2; k++) for (size_t j = 0; j < direct[k]; j++) if (g[k][j] == to) { g[k].push_back(t + i); break; } }
    std::vector<Site> s; int seen = 0; for (size_t i = 0; i + 40 <= n; i++) if (t[i] == 0xE8) { BYTE* to = t + i + 5 + Rel(t + i + 1); for (int k = 0; k < 2; k++) for (BYTE* q : g[k]) if (q == to) { if (int d = Kind(t + i + 5, k == 0)) { seen |= 1 << d; s.push_back({ t + i + 1, Rel(t + i + 1) }); } } }
    if (seen != 0x1FE) return false;
    for (auto& x : s) { bool move = false; BYTE* to = x.at + 4 + x.old; for (BYTE* q : g[0]) move |= q == to; Put(x.at, (int)((BYTE*)(move ? &PadMv : &PadCi) - (x.at + 4))); } sites = s; return true; }
  bool AttachHud() { HMODULE h = GetModuleHandleA("RBRHUD.dll"); if (!h) return false; __try { return AttachModule((BYTE*)h); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
  bool AttachModule(BYTE* b) { auto* nt = (IMAGE_NT_HEADERS32*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); auto* s = IMAGE_FIRST_SECTION(nt); for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) if (!memcmp(s[i].Name, ".text", 6)) return Attach(b + s[i].VirtualAddress, s[i].Misc.VirtualSize); return false; }
  void Detach() { g_padMv = g_padCi = 0; for (auto& x : sites) Put(x.at, x.old); sites.clear(); }
  // Kazdy snimek: ukazat ridice, nebo (i = 0) vlastni auto
  void Use(const Inputs* i) { bool ok = false; if (i && !sites.empty()) __try { char* gm = *(char**)0x007EAC48; char* ext = *(char**)0x00893634; if (gm && ext && *(int*)(ext + 0x14) == i->stage) { int m = *(int*)(gm + 0x728); ok = m == 1 || m == 2; } } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    if (!ok) { g_padMv = g_padCi = 0; return; } memcpy(mv + 0x85C, &i->throttle, 20); *(char**)(mv + 0x4B8) = box; *(int*)(box + 0x54C) = *(int*)(ci + 0x170) = i->gear; *(float*)(ci + 0x0C) = i->speed; *(float*)(ci + 0x10) = i->rpm; g_padMv = mv; g_padCi = ci; }
};
