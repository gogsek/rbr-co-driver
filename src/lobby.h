#pragma once
// Spolecny start: co ridic spustil, kdo je pripraven, kdo ma pauzu. Do hry zapisuje jen odpocet pred startem, a to u spolujezdce.
// U ridice jen kdyz ma v RSF vypnutou pauzu odpoctu (pausecountdown), jinak by se pred startem nemel kdo zastavit.
#include <windows.h>
#include <d3d9.h>
#include <gdiplus.h>
#include <cstdio>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <map>
#include <string>
#include <vector>
#include "lang.h"
#pragma pack(push, 1)
struct LobbyMsg { int ver, mode, track, slot, rsf, tyre, weather, run, ready; char car[48]; float cd; int sky[7]; };
#pragma pack(pop)

// Cedule nahore na obrazovce
class Board {
  enum { W = 900, H = 130 }; ULONG_PTR gdi = 0; std::vector<DWORD> px; IDirect3DTexture9* tex = 0; IDirect3DDevice9* dev = 0; bool dirty = false; std::wstring a, b; int color = 0;
  void Paint() {
    if (!gdi) { Gdiplus::GdiplusStartupInput in; if (Gdiplus::GdiplusStartup(&gdi, &in, 0) != Gdiplus::Ok) { gdi = 0; return; } }
    px.assign(W * H, 0); using namespace Gdiplus; Bitmap bmp(W, H, W * 4, PixelFormat32bppRGB, (BYTE*)px.data()); Graphics g(&bmp); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); g.Clear(Color(28, 32, 44));
    static const BYTE c[3][3] = { { 245, 190, 40 }, { 70, 190, 90 }, { 225, 75, 60 } }; SolidBrush edge(Color(c[color][0], c[color][1], c[color][2])), white(Color(255, 255, 255)), grey(Color(205, 210, 222)); g.FillRectangle(&edge, 0, 0, W, 10);
    FontFamily ff(L"Segoe UI"); Font big(&ff, 42, FontStyleBold, UnitPixel), small_(&ff, 25, FontStyleRegular, UnitPixel); StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetFormatFlags(StringFormatFlagsNoWrap); sf.SetTrimming(StringTrimmingEllipsisCharacter);
    g.DrawString(a.c_str(), -1, &big, RectF(8, 14, W - 16.f, 58), &sf, &white); g.DrawString(b.c_str(), -1, &small_, RectF(8, 78, W - 16.f, 42), &sf, &grey);
  }
public:
  const std::wstring& Title() const { return a; } const std::wstring& Sub() const { return b; }
  void Set(const std::wstring& t, const std::wstring& s = L"", int c = 0) { if (t == a && s == b && c == color) return; a = t; b = s; color = c; if (!a.empty()) Paint(); dirty = true; }
  bool Save(const wchar_t* f) { if (px.empty()) return false; BITMAPFILEHEADER h{}; h.bfType = 0x4D42; h.bfOffBits = 54; h.bfSize = 54 + W * H * 4; BITMAPINFOHEADER i{ 40, W, -H, 1, 32 }; FILE* o = _wfopen(f, L"wb"); if (!o) return false; fwrite(&h, 14, 1, o); fwrite(&i, 40, 1, o); fwrite(px.data(), 4, W * H, o); fclose(o); return true; }
  // low: 0 nahore, 1 dole na strance pluginu, 2 uplne dole a mensi, at v hlavni nabidce nezakryva posledni radek
  bool Draw(IDirect3DDevice9* d, int low = 0, bool late = false) {
    if (a.empty() || px.empty()) return false; IDirect3DSurface9 *rt = 0, *bb = 0; bool main = SUCCEEDED(d->GetRenderTarget(0, &rt)) && SUCCEEDED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) && (late || rt == bb); D3DSURFACE_DESC sd{}; if (main) (late ? rt : bb)->GetDesc(&sd); if (rt) rt->Release(); if (bb) bb->Release(); if (!main || !sd.Height) return false;
    if (dev != d) { tex = 0; dev = d; } if (!tex) { if (FAILED(d->CreateTexture(W, H, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_MANAGED, &tex, 0)) && FAILED(d->CreateTexture(W, H, 1, D3DUSAGE_DYNAMIC, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &tex, 0))) { tex = 0; return false; } dirty = true; }
    if (dirty) { D3DLOCKED_RECT l; if (FAILED(tex->LockRect(0, &l, 0, 0))) return false; for (int y = 0; y < H; y++) memcpy((char*)l.pBits + y * l.Pitch, &px[y * W], W * 4); tex->UnlockRect(0); dirty = false; }
    IDirect3DStateBlock9* st = 0; if (FAILED(d->CreateStateBlock(D3DSBT_ALL, &st))) return false; float w = sd.Height * (low == 2 ? .6f : .75f), h = w * H / W, x = floorf((sd.Width - w) / 2) - .5f, y = floorf(sd.Height * (low == 2 ? .878f : low ? .8f : .07f)) - .5f; D3DVIEWPORT9 vp{ 0, 0, sd.Width, sd.Height, 0, 1 }; d->SetViewport(&vp);
    d->SetVertexShader(0); d->SetPixelShader(0); d->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1); d->SetTexture(0, tex); d->SetTexture(1, 0);
    static const DWORD rs[][2] = { { D3DRS_ZENABLE, 0 }, { D3DRS_ZWRITEENABLE, 0 }, { D3DRS_ALPHABLENDENABLE, 0 }, { D3DRS_ALPHATESTENABLE, 0 }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_LIGHTING, 0 }, { D3DRS_FOGENABLE, 0 }, { D3DRS_STENCILENABLE, 0 }, { D3DRS_SCISSORTESTENABLE, 0 }, { D3DRS_CLIPPLANEENABLE, 0 }, { D3DRS_SRGBWRITEENABLE, 0 }, { D3DRS_COLORWRITEENABLE, 15 } }; for (auto& r : rs) d->SetRenderState((D3DRENDERSTATETYPE)r[0], r[1]);
    d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1); d->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE); d->SetRenderState(D3DRS_TEXTUREFACTOR, 0xFFFFFFFF); d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1); d->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TFACTOR); d->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE); d->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0); d->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE); d->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    d->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); d->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); d->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, 0);
    struct V { float x, y, z, r, u, v; } q[4] = { { x, y, 0, 1, 0, 0 }, { x + w, y, 0, 1, 1, 0 }, { x, y + h, 0, 1, 0, 1 }, { x + w, y + h, 0, 1, 1, 1 } }; HRESULT r = d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(V)); st->Apply(); st->Release(); return SUCCEEDED(r);
  }
};

class Lobby {
  std::mutex mx; LobbyMsg out{}, in{}; double inAt = -1; int prev = -1, run = 0; bool racing = false, ready = false, released = false, keyWas = true; double readyAt = 0; float lastCd = 0; double want = 0, relAt = 0, lastNow = 0; bool stuck = false; FILE* log = 0; std::string root;
  struct Mem { int mode, ext, extTrack, track, slot, tyre, weather, set[22], more[16]; float cd, race; bool car; int hold; };
  static bool Read(Mem* m) { __try { char* gm = *(char**)0x007EAC48; char* ext = *(char**)0x00893634; if (!gm) return false; memset(m, 0, sizeof *m); m->mode = *(int*)(gm + 0x728); m->hold = *(int*)(gm + 0xC38); if (ext) { m->ext = *(int*)(ext + 0x10); m->extTrack = *(int*)(ext + 0x14); m->slot = *(int*)(ext + 0x18); }
      memcpy(m->set, (void*)0x01660800, sizeof m->set); memcpy(m->more, (void*)0x008938F8, sizeof m->more); bool live = m->mode == 1 || m->mode == 2; m->track = live ? m->extTrack : m->set[1]; if (!live) m->slot = m->set[2]; m->tyre = m->set[14]; m->weather = m->set[18];
      char* ci = *(char**)0x0165FC68; if (ci && (live || m->mode == 0x0A)) { m->cd = *(float*)(ci + 0x244); m->race = *(float*)(ci + 0x140); m->car = m->cd == m->cd; } return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
  static bool Hold(float v) { __try { char* ci = *(char**)0x0165FC68; if (!ci) return false; *(float*)(ci + 0x244) = v; return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
  // RSF drzi odpocet, dokud ma hra na +0xC38 jednicku; po vynulovani ho samo pusti svou cestou
  static bool Unhold() { __try { char* gm = *(char**)0x007EAC48; if (!gm || *(int*)(gm + 0xC38) != 1) return false; *(int*)(gm + 0xC38) = 0; return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
  static std::wstring Wide(const char* s) { wchar_t w[64]{}; MultiByteToWideChar(CP_ACP, 0, s, -1, w, 63); return w; }
  void Note(double now, const char* what, const Mem& m) { if (!log) return; fprintf(log, "%.2f;%s;stav %d;ext %d;trat %d/%d;auto %d;odpocet %.2f;cas %.2f;nastaveni", now, what, m.mode, m.ext, m.extTrack, m.set[1], m.slot, m.cd, m.race); for (int v : m.set) fprintf(log, " %d", v); fprintf(log, ";dalsi"); for (int v : m.more) fprintf(log, " %d", v); fputc('\n', log); fflush(log); }
public:
  std::atomic<int>* rtt = 0; bool gone = false; Board board; bool peerPaused = false, waiting = false, solo = false; int version = 0; float tuned = 0; std::wstring key = L"MEZERNÍK"; int role = 0, mode = -1;
  static bool Loaded(int m) { return m == 0x0A || m == 1 || m == 2; }
  static bool OnStage(int m) { return m == 5 || m == 0x0D || Loaded(m); }
  void Root(const std::string& r) { root = r; }
  // Auto podle Cars.ini: RSF tam k pozici zapisuje cislo a jmeno
  int CarOf(int slot, char* name, int n) { char s[16]; sprintf(s, "Car%02d", slot); std::string f = root + "\\Cars\\Cars.ini"; GetPrivateProfileStringA(s, "CarName", "", name, n, f.c_str()); return GetPrivateProfileIntA(s, "RSFCarID", 0, f.c_str()); }
  int SlotOf(const LobbyMsg& h) { char n[64]; if (h.rsf > 0) for (int i = 0; i < 8; i++) if (CarOf(i, n, 64) == h.rsf) return i; return h.rsf <= 0 && h.slot >= 0 && h.slot < 8 && CarOf(h.slot, n, 64) == 0 ? h.slot : -1; }
  // Puvodni trate nemaji jmeno v Tracks.ini, RSF ho ma ve svem seznamu
  void ReadNames() {
    if (namesRead) return; namesRead = true; FILE* f = fopen((root + "\\rsfdata\\cache\\stages_data.json").c_str(), "rb"); if (!f) return; std::string s; char b[65536]; size_t k; while ((k = fread(b, 1, sizeof b, f)) > 0) s.append(b, k); fclose(f);
    const std::string a = "{\"id\":\"", c = "\",\"name\":\""; for (size_t p = 0; (p = s.find(a, p)) != std::string::npos;) { p += a.size(); int id = atoi(s.c_str() + p); size_t q = s.find('"', p); if (q == std::string::npos) break; if (s.compare(q, c.size(), c)) continue; std::string n; for (q += c.size(); q < s.size() && s[q] != '"'; q++) { if (s[q] == '\\' && q + 1 < s.size()) { q++; if (s[q] == 'u') { n += '?'; q += 4; continue; } } n += s[q]; } if (id > 0 && !n.empty()) names[id] = n; p = q; }
  }
  std::string TrackName(int t) { char s[16], n[96]; sprintf(s, "Map%d", t); GetPrivateProfileStringA(s, "StageName", "", n, sizeof n, (root + "\\Maps\\Tracks.ini").c_str()); if (*n) return n; ReadNames(); auto i = names.find(t); if (i != names.end()) return i->second; sprintf(n, A("trat cislo %d"), t); return n; }
  std::wstring Car(const LobbyMsg& h) { return *h.car ? Wide(h.car) : T(L"auto z původní hry"); }
  std::wstring Sky(const LobbyMsg& h) { if (h.sky[0] != 1) return L""; static const wchar_t *tod[] = { L"ráno", L"poledne", L"večer" }, *wet[] = { L"sucho", L"vlhko", L"mokro" }; std::wstring s; if (h.sky[5] >= 0 && h.sky[5] < 3) s += std::wstring(L"  •  ") + T(tod[h.sky[5]]); if (h.sky[3] >= 0 && h.sky[3] < 3) s += std::wstring(L"  •  ") + T(wet[h.sky[3]]); return s; }
  // RSF si pri kazdem otevreni Practice precte posledni trat a auto z recent.ini. Predvyplni se tam volba ridice; zkousku spousti dal samo RSF.
  bool Prefill(const LobbyMsg& h, double now) {
    if (now - fillAt < .5) return filled; fillAt = now; std::string f = root + "\\rsfdata\\cache\\recent.ini"; FILE* i = fopen(f.c_str(), "rb"); if (!i) return filled = false; char old[512]{}; size_t n = fread(old, 1, 511, i); fclose(i); (void)n;
    int car = h.rsf > 0 ? h.rsf : 0; if (!car) { const char* p = strstr(old, "[PracticeCar]"); if (p) if ((p = strchr(p, '=')) != 0) car = atoi(p + 1); } if (car <= 0) return filled = false;
    char want[128]; sprintf(want, "[PracticeCar]\r\nid = %d\r\n\r\n[PracticeStage]\r\nid = %d\r\n\r\n", car, h.track); if (!strcmp(want, old)) return filled = true;
    FILE* o = fopen(f.c_str(), "wb"); if (!o) return filled = false; bool ok = fwrite(want, 1, strlen(want), o) == strlen(want); if (fclose(o)) ok = false; char t[90]; sprintf(t, "predvyplneno: trat %d auto %d %s", h.track, car, ok ? "ano" : "NE"); Event(now, t); return filled = ok; }
  // Trat musi byt opravdu na disku, jinak by hra pri nacitani spadla
  bool HasTrack(int t) { if (t <= 0 || t == 41 || t > 9999) return false; char s[16], n[MAX_PATH]; sprintf(s, "Map%d", t); GetPrivateProfileStringA(s, "TrackName", "", n, MAX_PATH, (root + "\\Maps\\Tracks.ini").c_str()); if (!*n) return false; WIN32_FIND_DATAA d; HANDLE h = FindFirstFileA((root + "\\" + n + "*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return false; FindClose(h); return true; }
  void Start(int r, const char* path) { Stop(); std::lock_guard<std::mutex> l(mx); role = r; out = {}; out.ver = 3; in = {}; inAt = -1; prev = -1; racing = ready = released = false; keyWas = true; board.Set(L""); if (path && *path) log = fopen(path, "w"); }
  void Stop() { if (log) { fclose(log); log = 0; } role = 0; waiting = peerPaused = false; board.Set(L""); }
  void Event(double now, const char* s) { if (log) { fprintf(log, "%.2f;%s\n", now, s); fflush(log); } }
  bool RsfHolds() { return !root.empty() && [&] { char v[16]; GetPrivateProfileStringA("drive", "pausecountdown", "false", v, 16, (root + "\\RallySimFans.ini").c_str()); return !_stricmp(v, "true"); }(); }
  void Receive(const LobbyMsg& m, double now) { std::lock_guard<std::mutex> l(mx); in = m; in.car[47] = 0; inAt = now; if (m.ready && m.cd > 0 && m.cd < GOING) { double z = now + m.cd; if (z < zeroAt || now - zeroSet > .6) { zeroAt = z; zeroSet = now; } zeroHeard = now; } }
  // Za jak dlouho ridic odstartuje, i s dobou cesty zpravy. Nejmin opozdena zprava rekne nejpresnejsi cas.
  bool DriverCd(double now, double& cd) { std::lock_guard<std::mutex> l(mx); if (now - zeroHeard > .5) return false; int r = rtt ? rtt->load() : -1; cd = zeroAt - now - (r > 0 ? std::min(r, 600) / 2000. : 0); return true; }
  LobbyMsg Out() { std::lock_guard<std::mutex> l(mx); return out; }
  bool Peer(LobbyMsg& m, double now) { std::lock_guard<std::mutex> l(mx); if (inAt < 0 || now - inAt > 3) return false; m = in; return true; }
  void Tick(double now, bool key_) {
    Mem m; if (!role || !Read(&m)) return; bool press = key_ && !keyWas; keyWas = key_; mode = m.mode;
    if (m.mode != prev) { Note(now, "zmena", m); if (m.mode == 5) { solo = false; racing = m.ext != 1 && m.ext != 2; ready = released = rsfHeld = false; expects = RsfHolds(); if (racing) run = run % 100000 + 1; } if (m.mode == 3 || m.mode == 8) solo = racing = ready = released = rsfHeld = false; prev = m.mode; }
    if (m.car && lastCd <= 0 && m.cd > 6.5f && m.race < .5f) solo = ready = released = rsfHeld = false; if (m.car) lastCd = m.cd; // restart zkousky
    // Start vede ridic: RSF mu drzi odpocet pred 3-2-1 a on ho pusti zapalovanim. Plugin u nej jen cte, ze se to stalo, a nic nezapisuje.
    if (role == 1 && racing && m.car && m.cd > 6.6f && m.hold == 1) { rsfHeld = true; released = false; }
    // Rezim, kde RSF pauzu nedela: odpocet jde sam. Ridici se do nej nesaha, spolujezdec se pripoji.
    if (role == 1 && racing && expects && !rsfHeld && m.mode == 1 && m.car && m.hold == 0 && m.cd > 0 && m.cd < 6.6f) { rsfHeld = released = true; Note(now, "RSF odpocet nedrzi, ridic jede", m); }
    if (rsfHeld && !released && m.mode == 1 && m.hold == 0) { released = true; Note(now, "ridic pustil odpocet", m); } bool byRsf = role == 1 && (rsfHeld || (expects && m.cd > 6.6f));
    LobbyMsg him{}; bool peer = Peer(him, now), counting = racing && (m.mode == 0x0A || m.mode == 1) && m.car && m.cd > 0 && m.cd <= 7.01f, running = racing && (m.mode == 1 || m.mode == 2) && m.car && m.cd <= 0;
    bool same = peer && him.track == m.track && Loaded(him.mode); if (same) solo = false;
    // Ridic dal restart driv, nez jsme odstartovali: zase cekame a ukaze se Pripraven, jinak by obrazovka mlcela.
    if (role == 2 && counting && released && !solo && same && !him.ready && him.cd > 6.2f && m.cd > 6.2f) { released = ready = false; want = 0; Note(now, "ridic dal restart, cekam", m); }
    bool other = peer && Loaded(him.mode) && him.track > 0 && him.track != m.track; waiting = counting && !released && peer;
    if (waiting && !byRsf) {
      if (press && other) { solo = released = true; Note(now, "start sam, kamarad ma jinou trat", m); } // jinak by odpocet drzel, dokud by hrac neodesel pres Esc
      else if (press) { if (!ready) { ready = true; readyAt = now; Note(now, "pripraven", m); } }
      // Spolujezdec jede, jakmile ridici bezi odpocet, i kdyz sam Pripraven nestiskl. 6,3: cekajici ridic starsi verze ho drzi na 6,5.
      if (same && him.ready && (ready || (role == 2 && (him.cd < 6.3f || gone)))) { released = true; Note(now, "start", m); }
      if (released) waiting = false; else if (m.cd < 6.5f) Hold(6.5f);
      if (released) { want = role == 2 && same && him.ready && (him.cd <= 0 || gone) ? .3 : 6.4; relAt = now; stuck = hurry = false; }
    }
    // Po uvolneni vede odpocet plugin: oba maji stejny cas a nikdo nemusi nic macknout. Kdyz ho RSF drzi, da vedet.
    double dt = std::min(.1, std::max(0., now - lastNow)); lastNow = now;
    if (released && !rsfHeld && racing && m.mode == 1 && m.car && m.cd > 0) {
      // Ridic vede. Kdyz mu odpocet jeste stoji, spolujezdec pocka; kdyz se rozjel driv (predcasny start), odstartuje hned taky.
      if (role == 2 && same && him.ready) { double c; if (him.cd <= 0 || gone) { if (want > .3) { want = m.cd > 6.6f ? .3 : .02; if (!hurry) { hurry = true; Note(now, "ridic uz jede", m); } } } else if (him.cd >= GOING) { if (want > 0 && now - relAt < 60) want = 6.4 + dt; } else if (DriverCd(now, c) && c > .3 && want > .3 && fabs(want - dt - c) > .03) want = c + dt; }
      // RSF si pri pauze zapamatuje, kolik odpocet zrovna ukazoval, a porad to vraci. Kdyz ho zastavi az po nasem zapisu, je to treba 6,4,
      // proto se pauza pozna jen podle +0xC38, ne podle casu. Jinak by odpocet potichu stal, dokud hrac neco nestiskne.
      bool held = m.hold == 1; if (held && Unhold() && unheldRun != run) { unheldRun = run; Note(now, "odpocet uvolnen", m); }
      if (!held && want > 0) { want = std::max(want - dt, m.cd > 6.6f ? .3 : 0.); if (m.cd > want + .1 || (role == 2 && fabs(m.cd - want) > .02)) Hold((float)std::max(want, .01)); else want = m.cd; }
      bool s = (m.cd > 6.6f || held) && now - relAt > 1; if (s && !stuck && stuckRun != run) { stuckRun = run; Note(now, "odpocet nekdo drzi", m); } stuck = s;
    } else { stuck = false; if (released && racing && m.mode == 0x0A) relAt = now; else if (!(m.mode == 2 && released)) want = 0; } // PRIPRAVEN uz pri nacitani: odpocet se povede, az se jizda ukaze
    if (m.mode == 5 || m.mode == 0x0D || m.mode == 1 || m.mode == 2 || m.mode == 0x0A || m.mode == 3) { std::lock_guard<std::mutex> l(mx); out.mode = m.mode; out.track = racing ? m.track : 0; out.slot = m.slot; out.tyre = m.tyre; out.weather = m.weather; out.cd = m.car ? m.cd : 7; out.sky[0] = racing && m.more[2] == m.track; const int from[] = { 3, 4, 5, 6, 14, 15 }; for (int i = 0; i < 6; i++) out.sky[i + 1] = m.more[from[i]]; out.run = racing ? run : 0; out.ready = ready || released || running; if (racing && carRun != run && m.slot >= 0 && m.slot < 8) { carRun = run; out.rsf = CarOf(m.slot, out.car, 48); } }
    else { std::lock_guard<std::mutex> l(mx); out.mode = m.mode; }
    peerPaused = running && peer && him.mode == 2 && him.track == m.track; const wchar_t* who = role == 1 ? L"Spolujezdec" : L"Řidič"; std::wstring w = who;
    if (waiting && other) board.Set(T(role == 2 ? L"MÁŠ JINOU TRAŤ NEŽ ŘIDIČ" : L"SPOLUJEZDEC MÁ JINOU TRAŤ"), (byRsf ? L"" : key + L" = " + T(L"START BEZ KAMARÁDA") + L"  •  ") + T(role == 2 ? L"Řidič jede " : L"Má ") + Wide(TrackName(him.track).c_str()), 2);
    else if (waiting && byRsf) board.Set(T(same ? L"START: PODRŽ ZAPALOVÁNÍ" : L"POČKEJ NA SPOLUJEZDCE"), T(!same ? (peer && OnStage(him.mode) ? L"Spolujezdec ještě načítá" : L"Spolujezdec ještě není na trati") : him.ready ? L"Spolujezdec je připraven" : L"Spolujezdec ještě není připraven"), same && him.ready ? 1 : 0);
    else if (waiting) {
      std::wstring s = T(!same ? w + (peer && OnStage(him.mode) ? L" ještě načítá" : L" ještě není na trati") : him.ready ? w + L" je připraven" : role == 2 ? L"Odpočet spustí řidič" : w + L" ještě není připraven"); if (role == 2 && peer && him.rsf != out.rsf) s += L"  •  " + T(L"jiné auto, řidič má ") + Car(him); else if (role == 2 && same && him.sky[0] == 1 && out.sky[0] == 1 && (him.sky[3] != out.sky[3] || him.sky[5] != out.sky[5])) s += L"  •  " + T(L"jiné počasí, řidič má ") + (Sky(him).size() > 5 ? Sky(him).substr(5) : L"");
      if (!ready) board.Set(key + L" = " + T(L"PŘIPRAVEN"), s, 0); else board.Set(T(L"PŘIPRAVEN") + L" ✓", s, 1);
    } else if (stuck && m.mode == 1) { bool gone = same && him.cd < 6.3f; board.Set(T(gone ? (role == 1 ? L"SPOLUJEZDEC UŽ STARTUJE, STISKNI START!" : L"ŘIDIČ UŽ STARTUJE, STISKNI START!") : L"STISKNI START"), T(L"RSF ti drží odpočet, pusť ho zapalováním."), gone ? 2 : 0); }
    else if (tuned > 0 && (m.mode == 1 || m.mode == 0x0A)) board.Set(F(L"NOTY %.1f s PŘEDEM", tuned), L"", 1);
    else if (peerPaused && m.mode == 1) board.Set(T(role == 1 ? L"SPOLUJEZDEC PAUZNUL HRU" : L"ŘIDIČ PAUZNUL HRU"), L"", 2);
    else if (running && m.mode == 1 && role == 2 && peer && him.mode == 3) board.Set(T(L"ŘIDIČ UKONČIL JÍZDU"), T(L"Ukonči zkoušku a vrať se na stránku Co-driver"), 2);
    else if (m.mode == 3 && role == 2 && peer && him.run > 0 && him.track > 0 && OnStage(him.mode)) { std::wstring name = Wide(TrackName(him.track).c_str()); if (!HasTrack(him.track)) board.Set(T(L"TUHLE TRAŤ NEMÁŠ"), name + L" (" + std::to_wstring(him.track) + L")", 2); else if (Prefill(him, now)) board.Set(T(L"ŘIDIČ JEDE: ") + name, T(L"Otevři Practice a dej Start Stage") + (him.sky[0] == 1 && (him.sky[5] != 1 || him.sky[3] != 0) ? L"  •  " + T(L"nastav") + Sky(him) : T(L", trať i auto jsou připravené")), 0); else board.Set(T(L"VYBER: ") + name, Car(him) + Sky(him), 0); }
    else if (m.mode == 3 && version) board.Set(T(L"MÁTE KAŽDÝ JINOU VERZI PLUGINU"), T(version == 1 ? L"Pošli kamarádovi svůj Co-driver.dll" : L"Vezmi si od kamaráda jeho Co-driver.dll"), 2);
    else board.Set(L"");
  }
  ~Lobby() { if (log) fclose(log); }
private:
  static constexpr float GOING = 6.42f; double zeroAt = 0, zeroSet = -10, zeroHeard = -10; bool hurry = false, rsfHeld = false, expects = false; int unheldRun = -1, stuckRun = -1; std::map<int, std::string> names; bool namesRead = false; int carRun = -1; double fillAt = -10; bool filled = false;
};
