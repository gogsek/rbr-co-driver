#pragma once
// Ovladace PlayStation (DualSense, DualShock 4) primo pres HID. Pres Bluetooth je hra nebo Steam prepne do plneho rezimu
// a DirectInput z nich pak neprecte nic. Cte se jen sdilene, do ovladace se nic neposila.
#include <windows.h>
#include <setupapi.h>
extern "C" {
#include <hidsdi.h>
}
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "hid.lib")

class Sony {
  struct Dev { std::string path, id; HANDLE h; OVERLAPPED o; BYTE r[1024]; WORD pid; bool bt, wait; BYTE b[128]; int hat; ULONGLONG at; };
  std::vector<Dev*> devs;
  static WORD Pid(const char* p) { static const WORD k[] = { 0x0CE6, 0x0DF2, 0x05C4, 0x09CC, 0x0BA0 }; for (WORD i : k) { char u[24], t[24]; sprintf(u, "vid_054c&pid_%04x", i); sprintf(t, "vid&0002054c_pid&%04x", i); if (strstr(p, u) || strstr(p, t)) return i; } return 0; }
  static void Close(Dev* d) { CancelIo(d->h); DWORD n; if (d->wait) GetOverlappedResult(d->h, &d->o, &n, TRUE); CloseHandle(d->h); CloseHandle(d->o.hEvent); delete d; }
public:
  // Cisla tlacitek jsou stejna jako v DirectInput: 0 ctverec, 1 krizek, 2 kolecko, 3 trojuhelnik, 4 L1, 5 R1, 6 L2, 7 R2, 8 Create, 9 Options, 10 L3, 11 R3, 12 PS, 13 touchpad
  static bool Parse(const BYTE* r, DWORD n, WORD pid, bool bt, BYTE* b, int* hat) {
    bool five = pid == 0x0CE6 || pid == 0x0DF2; int at = r[0] == 0x01 ? (five && !bt ? 8 : 5) : bt && five && r[0] == 0x31 ? 9 : bt && !five && r[0] == 0x11 ? 7 : -1; if (at < 0 || n < (DWORD)at + 3) return false;
    memset(b, 0, 128); for (int i = 0; i < 4; i++) b[i] = r[at] >> (4 + i) & 1; for (int i = 0; i < 8; i++) b[4 + i] = r[at + 1] >> i & 1; b[12] = r[at + 2] & 1; b[13] = r[at + 2] >> 1 & 1; int h = r[at] & 15; *hat = h < 8 && h % 2 == 0 ? h / 2 : -1; return true; }
  void Look() {
    GUID g; HidD_GetHidGuid(&g); HDEVINFO s = SetupDiGetClassDevsA(&g, 0, 0, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE); if (s == INVALID_HANDLE_VALUE) return; SP_DEVICE_INTERFACE_DATA i{ sizeof i };
    for (DWORD k = 0; SetupDiEnumDeviceInterfaces(s, 0, &g, k, &i); k++) {
      alignas(8) char buf[1024]; auto* t = (SP_DEVICE_INTERFACE_DETAIL_DATA_A*)buf; t->cbSize = sizeof *t; if (!SetupDiGetDeviceInterfaceDetailA(s, &i, t, sizeof buf, 0, 0)) continue; std::string p = t->DevicePath; for (char& c : p) c = (char)tolower((unsigned char)c); WORD pid = Pid(p.c_str()); if (!pid) continue; bool have = false; for (Dev* d : devs) have |= d->path == p; if (have) continue;
      HANDLE h = CreateFileA(t->DevicePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, 0); if (h == INVALID_HANDLE_VALUE) continue;
      PHIDP_PREPARSED_DATA pd; HIDP_CAPS c{}; bool ok = false; if (HidD_GetPreparsedData(h, &pd)) { ok = HidP_GetCaps(pd, &c) == HIDP_STATUS_SUCCESS; HidD_FreePreparsedData(pd); } if (!ok || c.UsagePage != 1 || (c.Usage != 5 && c.Usage != 4) || c.InputReportByteLength < 10 || c.InputReportByteLength > sizeof Dev::r) { CloseHandle(h); continue; }
      Dev* d = new Dev(); d->path = p; d->h = h; d->pid = pid; d->bt = c.InputReportByteLength != 64; d->hat = -1; d->o.hEvent = CreateEventA(0, TRUE, FALSE, 0); int same = 0; for (Dev* e : devs) same += e->pid == pid; char id[40]; sprintf(id, "50530000000000000000000000%04x%02x", pid, same); d->id = id; d->b[0] = 0; devs.push_back(d); }
    SetupDiDestroyDeviceInfoList(s);
  }
  // Precte vsechno, co mezitim prislo; odpojeny ovladac zavre
  void Read() { for (size_t k = 0; k < devs.size();) { Dev* d = devs[k]; bool dead = false; for (int n = 0; n < 64; n++) { DWORD got = 0; BOOL ok; if (d->wait) ok = GetOverlappedResult(d->h, &d->o, &got, FALSE); else { ResetEvent(d->o.hEvent); HANDLE e = d->o.hEvent; d->o = {}; d->o.hEvent = e; ok = ReadFile(d->h, d->r, Len(d), &got, &d->o); if (ok) ok = GetOverlappedResult(d->h, &d->o, &got, FALSE); } if (!ok) { DWORD w = GetLastError(); d->wait = w == ERROR_IO_PENDING || w == ERROR_IO_INCOMPLETE; dead = !d->wait; break; } d->wait = false; if (Parse(d->r, got, d->pid, d->bt, d->b, &d->hat)) d->at = GetTickCount64(); } if (dead) { Close(d); devs.erase(devs.begin() + k); } else k++; } }
  static DWORD Len(Dev* d) { return sizeof d->r; }
  bool Any() const { for (Dev* d : devs) { if (d->hat >= 0) return true; for (int i = 0; i < 14; i++) if (d->b[i]) return true; } return false; }
  bool Cross() const { for (Dev* d : devs) if (d->b[1]) return true; return false; }
  template <typename S> void Add(std::vector<S>& o) const { for (Dev* d : devs) { S s; s.id = d->id; memcpy(s.b, d->b, 128); s.hat = d->hat; o.push_back(s); } }
  size_t Count() const { return devs.size(); }
  // Zapnuty ovladac posila data porad; vypnuty, jen sparovany, zustane ve Windows videt, ale mlci
  bool Live() const { for (Dev* d : devs) if (d->at && GetTickCount64() - d->at < 2000) return true; return false; }
  void Stop() { for (Dev* d : devs) Close(d); devs.clear(); }
  ~Sony() { Stop(); }
};
