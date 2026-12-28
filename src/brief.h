#pragma once
// Strucne noty: necha jen slova, ktera meni jizdu, aby je spolujezdec stihl rict.
#include "notes_data.h"
// Karty bez zatacky: 0 = vynechat, jinak cislo karty, ktera se ukaze
static int BriefCard(int id) {
  switch (id) {
    case 12: case 2240: case 2093: case 2094: case 124: case 125: case 15: case 2222: case 2326: case 2185: case 2220: case 2109: case 2191: case 2085: case 2600: case 2277: case 2086: case 376: case 2268: case 387: case 2611: case 2507: case 2508: case 2521: case 2518: return 0;
    case 18: case 2270: case 2244: case 2271: case 303: case 304: return 32;
    case 16: case 2269: case 2029: case 2258: case 2193: case 2194: case 2192: case 2090: case 2195: case 2245: case 2225: return 340;
    case 2219: return 2185; case 2024: return 361; case 300: case 2092: case 2237: return 19; case 2107: case 2087: case 2108: case 2190: case 2189: case 2196: return 20; case 2088: return 2516;
    case 293: case 255: case 2221: case 2327: return 14; case 551: case 2275: return 217; case 277: case 2217: case 2204: return 268; case 200: case 2210: return 27;
  } return id;
}
static void BriefMods(Note& n) {
  auto has = [](const std::wstring& t, const wchar_t* w) { return t.find(w) != t.npos; }; std::wstring keep; bool opens = (n.flags & OPENS) != 0; int f = n.flags & (1 | 4 | 32 | 64 | 1024 | OPENS); if (n.flags & 128) f |= 4;
  auto add = [&](const wchar_t* w) { if (keep.find(w) == keep.npos) keep += (keep.empty() ? L"" : L", ") + std::wstring(w); };
  for (size_t q = 0; q < n.post.size();) { size_t e = n.post.find(L", ", q); std::wstring t = n.post.substr(q, e == n.post.npos ? e : e - q); q = e == n.post.npos ? n.post.size() : e + 2;
    if (t == L"pak utahuje" || t == L"pak otevírá") add(t.c_str()); else if (has(t, L"utahuje")) f |= 4; else if (has(t, L"otevírá")) { f |= OPENS; opens = true; } else if (has(t, L"neřež")) f |= 32; else if (has(t, L"řezat")) f |= 64; else if (has(t, L"dlouhá") || t == L"delší") f |= 1024; else if (t.size() == 4 && !t.compare(0, 3, L"na ") && iswdigit(t[3])) { if (!n.to) { n.to = t[3] - L'0'; if (!opens) f |= 4; } }
    else if (has(t, L" uvnitř") && !has(t, L"drž") && !has(t, L"grip")) f |= 32; // prekazka uvnitr = nerezat
    else if (has(t, L"křižovat")) add(L"křižovatka"); else if (t == L"dvojitá" || t == L"hák" || t == L"klame") add(t.c_str()); else if (t == L"sráz venku") add(L"sráz"); else if (t == L"kluzký výjezd") add(L"kluzké");
    if (has(t, L"přes horizont") || t == L"na horizontu") add(L"horizont"); }
  if (f & 32) f &= ~64; if (!(f & (4 | OPENS))) n.to = 0; n.flags = f; n.post = keep; if (!n.pre.empty()) { bool turnOff = has(n.pre, L"odboč"), brief = has(n.pre, L"krátká"); n.pre = turnOff && brief ? L"odboč krátká" : turnOff ? L"odboč" : L"krátká"; }
}
static std::vector<Note> Brief(const std::vector<Note>& in) {
  std::vector<Note> o; for (Note n : in) {
    bool turn = TurnOf(n.id).side != 0; BriefMods(n); int id = turn ? n.id : BriefCard(n.id);
    if (!turn && !id) { if (!o.empty() && o.back().id != 21) { Note& p = o.back(); if (TurnOf(p.id).side) { p.flags |= n.flags & (4 | 32 | 64); if (n.to && !p.to) p.to = n.to; if (p.flags & 32) p.flags &= ~64; } if (n.gap > 0) p.gap = (p.gap > 0 ? p.gap : 0) + n.gap; else if (p.gap <= 0) p.gap = n.gap; } continue; }
    n.id = id; if (id == 32 && !o.empty() && o.back().id == 32 && n.d - o.back().d < 60) { o.back().gap = n.gap; continue; } o.push_back(n);
  }
  for (auto& n : o) if (n.gap < -1 || (n.gap > 0 && n.gap < 50)) n.gap = -1; return o;
}
