#pragma once
// Nacteni not trati a jejich ceske nazvy
#include <algorithm>
#include <string>
#include <vector>
#include <cmath>
#include "luppis.h"
#include "lang.h"
using std::min; using std::max;

static const int OPENS = 1 << 20; struct Note { int id, flags; float d; int gap = -1, to = 0; std::wstring pre, post; bool unsure = false; }; // gap: -1 nic, 0 "do", -2 "a", -3 "na", jinak metry k dalsi note; to = utahuje/otevira na stupen
struct Turn { int side, deg; };                        // side -1 leva, 1 prava, 0 neni zatacka
static Turn TurnOf(int id) { static const int l[] = { 8, 6, 5, 4, 3, 2 }; if (id >= 0 && id <= 5) return { -1, l[id] }; if (id == 26) return { -1, 1 }; if (id >= 6 && id <= 11) return { 1, l[11 - id] }; if (id == 25) return { 1, 1 };
  static const int v3[][3] = { { 102, -1, 7 }, { 112, 1, 7 }, { 2040, -1, 9 }, { 2041, 1, 9 }, { 2061, -1, 8 }, { 2055, 1, 8 }, { 2060, -1, 7 }, { 2054, 1, 7 }, { 2263, -1, 6 }, { 2262, 1, 6 }, { 2059, -1, 5 }, { 2053, 1, 5 }, { 2058, -1, 4 }, { 2052, 1, 4 }, { 2057, -1, 3 }, { 2051, 1, 3 }, { 2056, -1, 2 }, { 2050, 1, 2 } }; for (auto& v : v3) if (v[0] == id) return { v[1], v[2] }; return { 0, 0 }; }
// Opak TurnOf: cislo znacky pro stranu a stupen
static int TurnId(int side, int deg) { for (int i = 0; i < 3000; i++) { Turn t = TurnOf(i); if (t.side == side && t.deg == deg) return i; } return 28; }
static int IconOf(int id) { const Extra* e = ExtraOf(id); return e && e->icon ? e->icon : id; }
static const wchar_t* NameOf(int id) { switch (id) { case 12: return L"kroutí"; case 14: return L"zužuje"; case 15: return L"rozšiřuje"; case 16: return L"přes horizont"; case 17: return L"brod"; case 18: return L"opatrně"; case 19: return L"hrbol"; case 20: return L"skok"; case 21: return L"START"; case 22: return L"CÍL"; case 23: return L"mezičas"; case 27: return L"most"; case 28: return L"rovně"; case 29: return L"drž vpravo"; case 30: return L"drž vlevo"; case 31: return L"drž střed"; case 32: return L"pozor"; } const Extra* e = ExtraOf(id); return e && e->text ? e->text : L"?"; }
static std::wstring ModsOf(const Note& n) { std::wstring s; auto a = [&](int b, std::wstring t) { if (n.flags & b) { if (!s.empty()) s += L", "; s += TList(t); } }; std::wstring na = T(L"#na"), to = n.to ? (na.empty() ? L" " : L" " + na + L" ") + DegOf(n.to) : L""; a(1024, L"dlouhá"); a(1, L"zužuje"); a(2, L"rozšiřuje"); a(4, L"utahuje"); if (n.flags & 4) s += to; a(OPENS, L"otevírá"); if ((n.flags & OPENS) && !(n.flags & 4)) s += to; a(128, L"hodně utahuje"); a(32, L"neřež"); a(64, L"řezat"); a(8192, L"možná"); for (size_t q = 0; q < n.post.size();) { size_t e = n.post.find(L", ", q); std::wstring t = n.post.substr(q, e == n.post.npos ? e : e - q); q = e == n.post.npos ? n.post.size() : e + 2; s += s.empty() ? L"" : L", "; if (t.size() == 4 && !t.compare(0, 3, L"na ") && iswdigit(t[3])) s += (na.empty() ? L"" : na + L" ") + DegOf(t[3] - L'0'); else s += T(t); } return s; }
static std::wstring ShortOf(const Note& n) { Turn t = TurnOf(n.id); if (!t.side) return T(NameOf(n.id)); std::wstring s = T(t.side < 0 ? L"#L" : L"#P"), d = DegOf(t.deg); if (Named(t.deg)) return d + L" " + s; /* jako ve WRC: hairpin L */ return g_order ? d + s : s + d; }
static std::wstring TextOf(const Note& n) { std::wstring m = ModsOf(n), t = ShortOf(n); if (!n.pre.empty()) { const std::wstring* w = Words::Get().Find(n.pre, g_lang); std::wstring p = w ? *w : L""; if (!w) for (size_t q = 0; q < n.pre.size();) { size_t e = n.pre.find(L' ', q); std::wstring k = n.pre.substr(q, e == n.pre.npos ? e : e - q); if (k == L"velmi" && e != n.pre.npos) { e = n.pre.find(L' ', e + 1); k = n.pre.substr(q, e == n.pre.npos ? e : e - q); } q = e == n.pre.npos ? n.pre.size() : e + 1; p += (p.empty() ? L"" : L" ") + T(k); } t = p + L" " + t; } if (!m.empty()) t += L" " + m; return n.unsure ? T(L"asi") + L" " + t : t; }
static std::wstring GapOf(int gap) { return gap == 0 ? T(L"do") : gap == -2 ? T(L"a") : gap == -3 ? T(L"na") : gap > 0 ? std::to_wstring(gap) : L""; }

// Slozi syrove znacky do karet: doplnky pripoji k note, spojky a vzdalenosti mezi ne
static bool Compose(std::vector<Note>& all, std::vector<Note>& out) {
  out.clear(); bool fin = false; for (auto& x : all) fin |= x.id == 22 && x.d > 50; if (!fin) return false; std::stable_sort(all.begin(), all.end(), [](const Note& a, const Note& c) { return a.d < c.d; }); float call = -1; std::wstring pre;
  for (auto& x : all) {
    Note* p = out.empty() || out.back().id == 21 || out.back().id == 23 ? 0 : &out.back(); auto word = [&](const wchar_t* w) { if (p && *w) p->post += (p->post.empty() ? L"" : L", ") + std::wstring(w); };
    switch (x.id) { case 24: case 2104: case 2105: case 4074: case 4075: case 4076: case 4078: case 4079: case 4085: case 4086: case 4087: continue; case 13: call = x.d; continue;
      case 4084: case 2025: if (p) p->gap = -2; call = -1; continue; case 4083: if (p) p->gap = 0; call = -1; continue; case 4082: if (p) p->gap = -3; call = -1; continue;
      case 4088: if (p) p->flags |= 4; continue; case 4089: if (p) p->flags |= 128; continue; case 4090: if (p) p->flags |= 64; continue; case 4091: if (p) p->flags |= 32; continue; case 4092: if (p) p->flags |= 1024; continue; case 4093: if (p) p->flags |= 8192; continue; }
    const Extra* e = ExtraOf(x.id); if (!TurnOf(x.id).side && e) { if (e->kind == 'M') { word(e->text); continue; } if (e->kind == 'P') { pre += (pre.empty() ? L"" : L" ") + std::wstring(e->text); continue; } if (e->kind == 'T' || e->kind == 'O') { if (p) { p->flags |= e->kind == 'T' ? 4 : OPENS; if (e->icon) p->to = e->icon; } continue; } }
    if (!e && !TurnOf(x.id).side && !wcscmp(NameOf(x.id), L"?")) continue; // neznama znacka
    if (call >= 0 && !out.empty()) { float g = x.d - call; out.back().gap = g < 10 ? 0 : (int)(floorf(g / 10 + .5f) * 10); } call = -1; x.pre = pre; pre.clear(); out.push_back(x);
  }
  return true;
}
// Noty ulozene v INI (Luppis, MyPacenotes)
static bool ReadIni(const std::wstring& file, std::vector<Note>& out, std::vector<Note>* raw = 0) {
  out.clear(); FILE* f = _wfopen(file.c_str(), L"rb"); if (!f) return false; std::vector<Note> all; char l[256]; Note x{ -1, 0, -1e9f }; auto put = [&] { if (x.id >= 0 && x.d > -1000 && x.d < 100000 && x.id != 4094 && x.id != 4095) all.push_back(x); x = Note{ -1, 0, -1e9f }; };
  while (fgets(l, sizeof l, f) && all.size() < 20000) { char* v = strchr(l, '='); if (l[0] == '[') { put(); continue; } if (!v) continue; v++; if (!strncmp(l, "type", 4)) x.id = (int)(strtoul(v, 0, 10) & 0xFFFF); else if (!strncmp(l, "distance", 8)) x.d = (float)atof(v); else if (!strncmp(l, "flag", 4)) { unsigned long q = strtoul(v, 0, 10); x.flags = q < 65536 ? (int)(q & (1 | 2 | 4 | 32 | 64 | 128 | 1024 | 8192)) : 0; } } put(); fclose(f); if (raw) *raw = all; return Compose(all, out);
}

static bool ReadNotes(const std::wstring& file, std::vector<Note>& out) {
  out.clear(); FILE* f = _wfopen(file.c_str(), L"rb"); if (!f) return false; fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET); std::vector<char> b(max(len, 0L)); size_t got = len > 0 ? fread(b.data(), 1, len, f) : 0; fclose(f); if (len < 0x80 || got != (size_t)len) return false;
  int n, o; memcpy(&n, &b[0x5C], 4); memcpy(&o, &b[0x7C], 4); if (n < 1 || n > 5000 || o < 0 || (long long)o + 12LL * n > len) return false; std::vector<Note> all; bool start = false; int junk = 0;
  for (int i = 0; i < n; i++) { Note x{}; memcpy(&x.id, &b[o + 12 * i], 4); memcpy(&x.flags, &b[o + 12 * i + 4], 4); memcpy(&x.d, &b[o + 12 * i + 8], 4); x.gap = -1; if (x.id < 0 || x.id > 20000 || !(x.d > -1000 && x.d < 100000)) { if (++junk > 16) return false; continue; } if (x.flags < 0 || x.flags > 65535) x.flags = 0; /* nektere trate maji na zacatku par nesmyslnych zaznamu */ start |= x.id == 21; all.push_back(x); }
  return start && Compose(all, out);
}
static std::vector<std::wstring> List(const std::wstring& mask) { std::vector<std::wstring> r; WIN32_FIND_DATAW w; HANDLE h = FindFirstFileW(mask.c_str(), &w); if (h == INVALID_HANDLE_VALUE) return r; do r.push_back(w.cFileName); while (FindNextFileW(h, &w)); FindClose(h); std::sort(r.begin(), r.end()); return r; }
// Nazev trate podle cisla ze seznamu RSF
static std::wstring StageName(const std::wstring& root, int track) {
  FILE* f = _wfopen((root + L"\\rsfdata\\cache\\stages_data.json").c_str(), L"rb"); if (!f) return L""; std::string s; char b[8192]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); size_t a = s.find("{\"id\":\"" + std::to_string(track) + "\",\"name\":\""); if (a == s.npos) return L""; a = s.find("\"name\":\"", a) + 8; std::string u; std::wstring r; auto flush = [&] { if (u.empty()) return; int k = MultiByteToWideChar(CP_UTF8, 0, u.data(), (int)u.size(), 0, 0); std::wstring w(k, 0); MultiByteToWideChar(CP_UTF8, 0, u.data(), (int)u.size(), &w[0], k); r += w; u.clear(); };
  for (; a < s.size() && s[a] != '"'; a++) if (s[a] == '\\' && a + 1 < s.size()) { if (s[++a] == 'u' && a + 4 < s.size()) { flush(); r += (wchar_t)strtoul(s.substr(a + 1, 4).c_str(), 0, 16); a += 4; } else u += s[a]; } else u += s[a]; flush(); return r;
}
static bool IsLuppis(std::wstring n) { for (auto& c : n) c = towlower(c); return n.find(L"luppis") != n.npos; }
// Nazev bez hacku, mezer a znamenek, protoze slozky je maji nahrazene
static std::wstring Plain(const std::wstring& n) { wchar_t b[600]; int k = FoldStringW(MAP_COMPOSITE, n.c_str(), (int)min(n.size(), (size_t)250), b, 600); std::wstring r; for (int i = 0; i < k; i++) if ((b[i] >= L'0' && b[i] <= L'9') || (b[i] >= L'a' && b[i] <= L'z')) r += b[i]; else if (b[i] >= L'A' && b[i] <= L'Z') r += (wchar_t)(b[i] + 32); return r; }
// Snehove a obracene verze, ktere vlastni Luppis noty nemaji, ale jedou po stejne ceste jako jina trat
static const wchar_t* TwinOf(int track) { switch (track) { case 150: return L"Pribram Reversed"; case 333: return L"Maton I"; case 334: return L"Maton II"; case 420: return L"Pian del Colle"; case 421: return L"Pian del Colle Reversed"; } return 0; }
static float EndOf(const std::vector<Note>& n, int id) { for (auto& x : n) if (x.id == id) return x.d; return -1e9f; }
// source: 0 = vlastni noty, pak Luppis, pak puvodni; 1 = Luppis (kdyz neni, tak vlastni a puvodni); 2 = puvodni noty trate (kdyz nejsou, tak Luppis)
// Poradi pro 1: Luppis v MyPacenotes, Luppis u trate, vlastni upravene noty, puvodni noty trate
static bool FindNotes(const std::wstring& maps, int track, std::vector<Note>& out, std::wstring* from = 0, int source = 1) {
  std::wstring root = maps.substr(0, maps.rfind(L'\\')), id = std::to_wstring(track), name = StageName(root, track), src; std::vector<std::wstring> best, own; auto add = [&](const std::wstring& dir) { for (auto& n : List(dir + L"\\*.ini")) { std::wstring low = n; for (auto& c : low) c = towlower(c); if (IsLuppis(n)) best.push_back(dir + L"\\" + n); else if (low.find(L"_default.ini") == low.npos && low.compare(0, 5, L"track")) own.push_back(dir + L"\\" + n); } };
  auto dirs = List(maps + L"\\" + id + L"-*"); std::wstring my = root + L"\\Plugins\\NGPCarMenu\\MyPacenotes\\"; std::vector<std::wstring> want; if (!name.empty()) want.push_back(Plain(name)); for (auto& x : dirs) want.push_back(Plain(x.substr(id.size() + 1))); auto have = want.empty() ? want : List(my + L"*"); for (auto& w : want) { if (w.empty() || !best.empty()) continue; for (auto& h : have) if (Plain(h) == w) add(my + h); } size_t mine = own.size(); for (auto& x : dirs) add(maps + L"\\" + x); std::vector<std::wstring> last(own.begin() + mine, own.end()); own.resize(mine);
  if (own.size() > 1) std::stable_sort(own.begin(), own.end(), [](const std::wstring& a, const std::wstring& b) { auto t = [](const std::wstring& f) { WIN32_FILE_ATTRIBUTE_DATA d{}; GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &d); return ((unsigned long long)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime; }; return t(a) > t(b); }); // z vic vlastnich ty naposledy ulozene, stejne jako hra
  best.insert(source == 0 ? best.begin() : best.end(), own.begin(), own.end()); auto ini = [&] { for (auto& f : best) if (ReadIni(f, out)) { if (from) *from = f; return true; } return false; }; if (source != 2 && ini()) return true;
  std::vector<std::wstring> dls; for (auto& n : List(maps + L"\\track-" + id + L"_*.dls")) dls.push_back(maps + L"\\" + n); for (auto& x : dirs) for (auto& n : List(maps + L"\\" + x + L"\\track-" + id + L"_*.dls")) dls.push_back(maps + L"\\" + x + L"\\" + n); for (auto& f : dls) if (ReadNotes(f, out)) { if (from) *from = f; if (const wchar_t* w = source == 2 ? 0 : TwinOf(track)) { std::vector<Note> t; for (auto& n : List(my + w + L"\\*.ini")) if (IsLuppis(n) && ReadIni(my + w + L"\\" + n, t) && fabsf(EndOf(t, 21) - EndOf(out, 21)) < 2 && fabsf(EndOf(t, 22) - EndOf(out, 22)) < 2) { out = t; if (from) *from = my + w + L"\\" + n; break; } } return true; } if (source == 2 && ini()) return true; for (auto& f : last) if (ReadIni(f, out)) { if (from) *from = f; return true; } out.clear(); return false;
}