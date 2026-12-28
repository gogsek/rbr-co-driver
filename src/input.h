#pragma once
// Tlacitka na volantu, ovladaci a klavesnici. Volanty se ctou pres DirectInput ve vlastnim vlakne, aby pomale zarizeni nikdy nezdrzelo obraz.
#include <windows.h>
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "sony.h"
#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")

// Ulozeni: "k33" klavesa, "d<oznaceni zarizeni>:5" tlacitko; 200 az 203 = krizek nahoru, vpravo, dolu, vlevo
struct Bind {
  int kind = 0, num = 0; std::string dev;
  static Bind Parse(const char* s) { Bind b; int n; if (sscanf(s, "k%d", &n) == 1 && n > 0 && n < 255) { b.kind = 1; b.num = n; } else if (s[0] == 'd' && strlen(s) > 34 && s[33] == ':' && ((n = atoi(s + 34)) >= 0) && (n < 128 || (n >= 200 && n < 204))) { b.kind = 2; b.dev.assign(s + 1, 32); b.num = n; } return b; }
  std::string Save() const { char t[60] = ""; if (kind == 1) sprintf(t, "k%d", num); if (kind == 2) sprintf(t, "d%.32s:%d", dev.c_str(), num); return t; }
  std::string Name() const { char n[40]; if (kind == 1) { if (num == VK_PRIOR) return "Page Up"; if (num == VK_NEXT) return "Page Down"; if (num == VK_SPACE) return "Mezernik"; if (GetKeyNameTextA(MapVirtualKeyA(num, 0) << 16, n, 40)) { for (char* c = n; *c; c++) if ((unsigned char)*c > 126) *c = '?'; return n; } sprintf(n, "klavesa %d", num); return n; } if (kind == 2) { static const char* h[] = { "nahoru", "vpravo", "dolu", "vlevo" }; if (num >= 200) sprintf(n, "krizek %s", h[num - 200]); else sprintf(n, "tlacitko %d", num + 1); return n; } return "-"; }
  bool operator==(const Bind& o) const { return kind == o.kind && dev == o.dev && num == o.num; }
};
class Input {
public:
  struct State { std::string id; BYTE b[128]; int hat; }; // hat -1 nebo 0 az 3
private:
  struct Dev { std::string id; IDirectInputDevice8A* d; }; std::vector<Dev> devs; std::vector<State> snap; std::mutex mx; std::thread th; std::atomic<bool> run{ false }, padX{ false }, ask{ false }; std::atomic<int> padKind{ 0 }; std::atomic<ULONGLONG> padAt{ 0 }, keyAt{ 0 }; IDirectInput8A* di = 0; HWND wnd = 0;
  static std::string Id(const GUID& g) { char t[33]; const BYTE* p = (const BYTE*)&g; for (int i = 0; i < 16; i++) sprintf(t + 2 * i, "%02x", p[i]); return t; }
  static BOOL CALLBACK Found(const DIDEVICEINSTANCEA* i, void* me) { Input* s = (Input*)me; std::string id = Id(i->guidInstance); for (auto& d : s->devs) if (d.id == id) return DIENUM_CONTINUE; IDirectInputDevice8A* d = 0; if (FAILED(s->di->CreateDevice(i->guidInstance, &d, 0)) || !d) return DIENUM_CONTINUE; if (FAILED(d->SetDataFormat(&c_dfDIJoystick2)) || FAILED(d->SetCooperativeLevel(s->wnd, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE))) { d->Release(); return DIENUM_CONTINUE; } d->Acquire(); s->devs.push_back({ id, d }); return s->devs.size() < 24 ? DIENUM_CONTINUE : DIENUM_STOP; }
  void Loop() {
    char p[MAX_PATH]; UINT k = GetSystemDirectoryA(p, MAX_PATH - 20); strcpy(p + k, "\\dinput8.dll"); typedef HRESULT(WINAPI * Make)(HINSTANCE, DWORD, REFIID, void**, IUnknown*); HMODULE m = LoadLibraryA(p); Make f = m ? (Make)GetProcAddress(m, "DirectInput8Create") : 0; wnd = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 1, 1, 0, 0, GetModuleHandleA(0), 0); if (f && wnd) f(GetModuleHandleA(0), DIRECTINPUT_VERSION, IID_IDirectInput8A, (void**)&di, 0);
    struct Pad { DWORD n; WORD b; BYTE l, r; SHORT a[4]; }; typedef DWORD(WINAPI * X)(DWORD, Pad*); HMODULE xm = LoadLibraryA("xinput1_4.dll"); X xi = xm ? (X)GetProcAddress(xm, "XInputGetState") : 0; ULONGLONG xAgain[4]{}, sonyLast = 0, xLast = 0, look = 0, sonyAt = 0; bool first = true, xDown[4]{}, xHave[4]{}; Sony sony;
    while (run) { ULONGLONG t = GetTickCount64(); MSG msg; while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
      if (di && (first || (ask && t > look))) { first = false; look = t + 3000; di->EnumDevices(DI8DEVCLASS_GAMECTRL, &Found, this, DIEDFL_ATTACHEDONLY); }
      if (t > sonyAt) { sonyAt = t + 3000; sony.Look(); } sony.Read();
      std::vector<State> now; sony.Add(now); bool lost = false; for (size_t i = 0; i < devs.size();) { DIJOYSTATE2 j{}; HRESULT h = devs[i].d->Poll(); if (FAILED(h)) { h = devs[i].d->Acquire(); if (SUCCEEDED(h)) devs[i].d->Poll(); } if (SUCCEEDED(h)) h = devs[i].d->GetDeviceState(sizeof j, &j); if (h == DIERR_UNPLUGGED || h == DIERR_INPUTLOST) { devs[i].d->Release(); devs.erase(devs.begin() + i); lost = true; continue; } State s; s.id = devs[i].id; memset(s.b, 0, 128); s.hat = -1; if (SUCCEEDED(h)) { for (int n = 0; n < 128; n++) s.b[n] = j.rgbButtons[n] >> 7; if (LOWORD(j.rgdwPOV[0]) != 0xFFFF && j.rgdwPOV[0] % 9000 == 0) s.hat = j.rgdwPOV[0] / 9000 % 4; } now.push_back(s); i++; } if (lost) ask = true;
      bool x = sony.Cross(); if (xi) for (int i = 0; i < 4; i++) if (t >= xAgain[i]) { Pad q{}; if (xi(i, &q)) { xAgain[i] = t + 3000 + 200 * i; xDown[i] = xHave[i] = false; } else { xHave[i] = true; xDown[i] = (q.b & 0x5000) != 0; if (q.b || q.l > 60 || q.r > 60) xLast = t; } } for (bool d : xDown) x |= d; padX = x; // A nebo X
      if (sony.Any()) sonyLast = t; bool ps = sony.Live(), xb = xHave[0] || xHave[1] || xHave[2] || xHave[3]; padKind = ps && (!xb || xLast <= sonyLast + 300) ? 1 : xb ? 2 : 0; padAt = max(sonyLast, xLast); // Steam umi z PlayStation udelat i Xbox, pak plati PlayStation
      { std::lock_guard<std::mutex> l(mx); snap.swap(now); } Sleep(8); }
    for (auto& d : devs) { d.d->Unacquire(); d.d->Release(); } devs.clear(); if (di) { di->Release(); di = 0; } if (wnd) { DestroyWindow(wnd); wnd = 0; }
  }
  bool keys[256]{}; std::vector<State> was; bool armed = false;
public:
  bool (*front)() = [] { DWORD p = 0; GetWindowThreadProcessId(GetForegroundWindow(), &p); return p == GetCurrentProcessId(); }; bool (*key)(int) = [](int k) { return (GetAsyncKeyState(k) & 0x8000) != 0; };
  void Start() { if (run) return; run = true; th = std::thread(&Input::Loop, this); }
  void Stop() { run = false; if (th.joinable()) th.join(); }
  ~Input() { Stop(); }
  void Set(const std::vector<State>& s) { std::lock_guard<std::mutex> l(mx); snap = s; }
  size_t Count() { std::lock_guard<std::mutex> l(mx); return snap.size(); }
  bool PadX() { return padX && front(); }
  // Cim hrac macka: 0 klavesnice, 1 ovladac PlayStation, 2 Xbox. Pripojeny ovladac ma prednost, dokud nekdo nesahne na mezernik.
  int Pad() { return padAt >= keyAt ? padKind.load() : 0; }
  void Keyed() { keyAt = GetTickCount64(); }
  void Fake(int kind, bool used) { padKind = kind; if (used) padAt = GetTickCount64() + 1; }
  bool Down(const Bind& b) { if (!b.kind || !front()) return false; if (b.kind == 1) return key(b.num); std::lock_guard<std::mutex> l(mx); for (auto& s : snap) if (s.id == b.dev) return b.num >= 200 ? s.hat == b.num - 200 : s.b[b.num] != 0; ask = true; return false; }
  void Arm() { armed = false; ask = true; }
  void Rest() { ask = false; }
  // Ceka na nove stisknute tlacitko; co se drzelo uz na zacatku (treba zarazeny stupen), se nepocita. Sipky, Enter a Esc patri nabidce.
  bool Learn(Bind& o) { if (!front()) return false; bool got = false; for (int k = 8; k < 255; k++) { bool d = key(k), skip = k == VK_RETURN || k == VK_ESCAPE || (k >= VK_LEFT && k <= VK_DOWN) || (k >= VK_SHIFT && k <= VK_MENU) || (k >= VK_LSHIFT && k <= VK_RMENU) || k == VK_LWIN || k == VK_RWIN || k == VK_TAB || k == VK_BACK; if (armed && d && !keys[k] && !skip && !got) { o = Bind(); o.kind = 1; o.num = k; got = true; } keys[k] = d; }
    std::vector<State> s; { std::lock_guard<std::mutex> l(mx); s = snap; } if (armed) for (auto& n : s) for (auto& w : was) if (w.id == n.id && !got) { for (int i = 0; i < 128 && !got; i++) if (n.b[i] && !w.b[i]) { o.kind = 2; o.dev = n.id; o.num = i; got = true; } if (!got && n.hat >= 0 && n.hat != w.hat) { o.kind = 2; o.dev = n.id; o.num = 200 + n.hat; got = true; } } was.swap(s); armed = true; return got; }
};
