#pragma once
// Vibrace ovladace u spolujezdce. Posila je RBRControls podle jeho vlastniho auta: PlayStation zpravou pres WriteFile, Xbox pres XInputSetState.
// Obe cesty se v pameti presmeruji sem a po dobu jizdy se sila motorku nuluje. Soubory RBRControls zustavaji beze zmeny.
#include <windows.h>
#include <atomic>
#include <cstring>

class Vibe {
public:
  struct Motors { WORD l, r; }; typedef DWORD(WINAPI * XSet)(DWORD, Motors*); typedef BOOL(WINAPI * Write)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
  static std::atomic<bool>& Mute() { static std::atomic<bool> m{ false }; return m; } static std::atomic<int>& Cut() { static std::atomic<int> n{ 0 }; return n; } // Cut: kolik zprav by jinak vibrovalo
  static XSet& OrigX() { static XSet f = 0; return f; } static Write& OrigW() { static Write f = 0; return f; }
  static DWORD Crc(const BYTE* p, DWORD n) { DWORD c = ~0u; auto add = [&](BYTE b) { c ^= b; for (int i = 0; i < 8; i++) c = c >> 1 ^ (c & 1 ? 0xEDB88320 : 0); }; add(0xA2); while (n--) add(*p++); return ~c; }
  // Vynuluje motorky a odpor spousti ve zprave pro DualSense nebo DualShock 4; ostatni data necha byt
  static bool Still(BYTE* r, DWORD n) {
    int m = -1, five = 0; bool bt = false; if (r[0] == 0x02 && n >= 0x2F && n <= 0x40) { m = 3; five = 1; } else if (r[0] == 0x31 && n == 0x4E) { m = 5; five = 3; bt = true; } else if (r[0] == 0x05 && n == 0x20) m = 4; else if (r[0] == 0x11 && n == 0x4E) { m = 6; bt = true; } else return false;
    if (r[m] || r[m + 1]) Cut()++; r[m] = r[m + 1] = 0; if (five && r[five] & 0x0C) for (int at : { 10, 21 }) { memset(r + five + at, 0, 11); r[five + at] = 5; } // 5 = spoust bez odporu
    if (bt) { DWORD c = Crc(r, n - 4); memcpy(r + n - 4, &c, 4); } return true; }
  static BOOL WINAPI HookW(HANDLE h, LPCVOID b, DWORD n, LPDWORD w, LPOVERLAPPED o) { if (o && b && n >= 0x20 && n <= 0x4E && Mute()) Still((BYTE*)b, n); return OrigW()(h, b, n, w, o); } // bezne soubory se zapisuji bez OVERLAPPED
  static DWORD WINAPI HookX(DWORD i, Motors* m) { if (m && Mute()) { if (m->l || m->r) Cut()++; Motors z{}; return OrigX()(i, &z); } return OrigX()(i, m); }
  static void** Import(BYTE* b, const char* dll, const char* fn) { auto* nt = (IMAGE_NT_HEADERS32*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); DWORD at = nt->OptionalHeader.DataDirectory[1].VirtualAddress; if (!at) return 0; for (auto* d = (IMAGE_IMPORT_DESCRIPTOR*)(b + at); d->Name; d++) { if (_stricmp((char*)b + d->Name, dll) || !d->OriginalFirstThunk) continue; auto* n = (DWORD*)(b + d->OriginalFirstThunk); for (int i = 0; n[i]; i++) if (!(n[i] >> 31) && !strcmp((char*)b + n[i] + 2, fn)) return (void**)(b + d->FirstThunk) + i; } return 0; }
  void **slotW = 0, **slotX = 0;
  bool Attach(HMODULE h) { if (slotW || slotX) return true; if (!h) return false; __try { return Find((BYTE*)h); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
  void Set(bool on) { if (Mute().exchange(on) == on || !on || !slotX || !OrigX()) return; Motors z{}; for (DWORD i = 0; i < 4; i++) OrigX()(i, &z); }
  void Detach() { Mute() = false; if (slotW && *slotW == (void*)&HookW) Put(slotW, (void*)OrigW()); if (slotX && *slotX == (void*)&HookX) Put(slotX, (void*)OrigX()); slotW = slotX = 0; }
private:
  static bool Put(void** at, void* v) { DWORD o; if (!VirtualProtect(at, 4, PAGE_READWRITE, &o)) return false; InterlockedExchangePointer(at, v); VirtualProtect(at, 4, o, &o); return true; }
  bool Find(BYTE* b) {
    if (void** s = Import(b, "KERNEL32.dll", "WriteFile")) { OrigW() = (Write)*s; if (Put(s, (void*)&HookW)) slotW = s; }
    auto* nt = (IMAGE_NT_HEADERS32*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); auto* c = IMAGE_FIRST_SECTION(nt); for (const char* n : { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" }) { HMODULE x = GetModuleHandleA(n); void* f = x ? (void*)GetProcAddress(x, "XInputSetState") : 0; if (!f) continue;
      for (int i = 0; i < nt->FileHeader.NumberOfSections && !slotX; i++) { if (!(c[i].Characteristics & IMAGE_SCN_MEM_WRITE)) continue; void** p = (void**)(b + c[i].VirtualAddress); for (DWORD k = 0; k < c[i].Misc.VirtualSize / 4; k++) if (p[k] == f) { OrigX() = (XSet)f; if (Put(p + k, (void*)&HookX)) slotX = p + k; break; } } }
    return slotW || slotX; }
};
