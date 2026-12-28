#pragma once
// Rozdeli noty na kratke casti a hlida, kdy se ma ktera odemknout a precist.
#include "notes_data.h"
#include <random>
class Calls {
public:
  enum { OFF = 0, READ = 1, WRC = 2 }; struct G { int a, b, st = 0; double read = 0; int odd = -1; bool wrong = false; Note say{}; }; struct Ev { int g, grade; double off; }; // off: o kolik vedle (- brzy, + pozde), NONE = nemereno
  static constexpr double NONE = 99; std::vector<Ev> log; // st: 0 zamcena, 2 odemcena, 3 prosla, 4 ztracena (krizek); odd: nejista nota, say: jak ji spolujezdec rekne, wrong: a je to spatne
  // Obtiznost: best, good = zelene, edge = kam az saha zluta (na lehke jeste plati), slow, quick = jak dlouho jede rucicka
  struct Level { double best, good, edge, slow, quick; bool see, guess, once; int pay, loss; }; // see: dalsi nota je videt predem, guess: zluta da nejistou notu, once: jen jeden pokus, pay, loss: body a trest v procentech
  enum { LEVELS = 4 }; static const Level& Rule(int i) { static const Level l[LEVELS] = { { .20, .45, .80, 1.7, 1.3, true, false, false, 50, 0 }, { .12, .30, .60, 1.3, 1.0, false, true, false, 100, 100 }, { .08, .20, .55, 1.1, .9, false, true, true, 150, 100 }, { .05, .12, .55, .9, .75, false, true, true, 200, 200 } }; return l[i < 0 || i >= LEVELS ? 1 : i]; }
  static const wchar_t* LevelName(int i) { static const wchar_t* n[LEVELS] = { L"lehká", L"normální", L"těžká", L"expert" }; return n[i < 0 || i >= LEVELS ? 1 : i]; }
  int level = 1; const Level& R() const { return Rule(level); } std::mt19937 rng{ std::random_device{}() };
  std::vector<G> g; int cur = 0, open = -1, grade = -1, combo = 0, best = 0, score = 0, cnt[5]{}, mode = WRC; double clock = 0, t0 = -1, nextAt = 0, gradeAt = -9, fill = 1.3, slow = 1.3, quick = 1.0, late = .6, lead = 5, behind = 0, peak = 0, readTo = 0, readAt = -9; bool fresh = true, started = false, early = false;
  void Build(const std::vector<Note>& n) {
    slow = fill = R().slow; quick = R().quick; late = R().edge; g.clear(); log.clear(); cur = combo = best = score = 0; open = grade = -1; memset(cnt, 0, sizeof cnt); clock = 0; t0 = -1; nextAt = 0; gradeAt = readAt = -9; fresh = true; started = early = false; peak = readTo = 0;
    for (int i = 0; i < (int)n.size(); i++) { if (n[i].id == 21 || n[i].id == 23) continue; if (!g.empty() && g.back().b == i - 1 && g.back().b - g.back().a < 3 && n[i].d - n[i - 1].d < 45 && n[i].d - n[g.back().a].d < 110) g.back().b = i; else g.push_back({ i, i }); }
    for (auto& q : g) q.read = ReadTime(n, q.a, q.b);
  }
  // Odhad, kolik sekund trva cast precist nahlas
  static double ReadTime(const std::vector<Note>& n, int a, int b) { double s = 0; for (int i = a; i <= b; i++) { std::wstring t = TextOf(n[i]) + L" " + GapOf(n[i].gap); bool v = false; for (size_t k = 0; k < t.size(); k++) { wchar_t c = towlower(t[k]); if (iswdigit(c)) { int d = 0; while (k < t.size() && iswdigit(t[k])) { d++; k++; } k--; s += d == 1 ? 1.6 : d == 2 ? 3 : 4; v = false; continue; } bool q = wcschr(L"aeiouyáéíóúůýěôäöüőűąęàâèêëîïûùœ", c) != 0; if (q && !v) s++; v = q; if (!q && iswalpha(c) && k + 1 < t.size() && iswdigit(t[k + 1])) s += 2; } } return s / 5.5; }
  // Delsi casti (3 a vic not) se odemykaji driv, podle poctu not a delky textu
  double Lead(const G& q) const { int c = q.b - q.a + 1; return lead + behind + (c > 2 ? min(3.0, .7 * (c - 2) + .5 * max(0.0, q.read - 3)) : 0); }
  double Fill() const { return t0 < 0 ? 0 : min(1.0, (clock - t0) / fill); }
  // Jen cteni: jak moc je kruh plny. Plny = prave prisla nova nota, chvili tak zustane, aby se poznala i stejna zatacka po stejne.
  double ReadFill() const { return clock - readAt < .35 ? 1 : Fill(); }
  double Off() const { return clock - t0 - fill; } // 0 = presny okamzik
  bool GradeShown() const { return grade >= 0 && clock - gradeAt < .9; }
  // Pred startem: kdyz je prvni cast tak blizko, ze by ji ridic po rozjezdu nestihl slyset, ukaze se hned pri odpoctu
  enum { PULL = 5 }; // zrychleni po startu v m/s2
  void Early(const std::vector<Note>& n, float pos) { if (!fresh || cur || open >= 0 || g.empty()) return; int i = 0; while (i < (int)g.size() && n[g[i].b].d < pos + 1) i++; if (i >= (int)g.size() || n[g[i].a].id == 22) return; auto close = [&](const G& q) { double t = lead + slow + q.read; return n[q.a].d - pos <= .5 * PULL * t * t; }; if (!close(g[i])) return;
    auto turn = [&](const G& q) { for (int k = q.a; k <= q.b; k++) if (TurnOf(n[k].id).side) return true; return false; };
    while (!turn(g[i]) && i + 1 < (int)g.size() && close(g[i + 1]) && g[i + 1].b - g[i].a < 4) { g[i].b = g[i + 1].b; g[i].read += g[i + 1].read; g.erase(g.begin() + i + 1); } // treba horizont pred zatackou: ukazou se spolu
    for (int k = 0; k < i; k++) g[k].st = 3; cur = i; Unlock(); readTo = 0; early = true; }
  void Update(const std::vector<Note>& n, float pos, float speed, double dt, bool press) {
    if (!started) { Early(n, pos); return; } clock += min(dt, .25); // ceka, az se auto rozjede
    double real = fabs(speed) / 3.6; peak = max(real, peak - dt * 1.2); double v = max(real, 15.0), go = max(v, .4 * real + .6 * peak); // go: po pomale zatacce auto zase zrychli, noty musi prijit driv
    while (cur < (int)g.size() && n[g[cur].a].d < pos + (fresh ? 5 : v * .7)) { g[cur].st = 3; if (!fresh && mode == WRC) Mark(4, -50, cur); cur++; t0 = -1; } fresh = false;
    if (open >= 0 && n[g[open].b].d < pos) open = -1; if (cur >= (int)g.size()) return;
    double way = n[g[cur].a].d - pos, ttn = way / go; if (clock < 12) ttn = min(ttn, (sqrt(real * real + 2 * PULL * max(0.0, way)) - real) / PULL); // po startu auto zrychluje, noty musi prijit driv
    double ld = Lead(g[cur]); if (t0 < 0 && clock >= nextAt && ttn <= ld + slow && (clock >= readTo - slow || ttn <= 3 + slow)) { t0 = clock; fill = min(slow, max(quick, ttn - ld)); } // kdyz noty nestihaji, rucicka jede rychleji
    if (t0 < 0) { if (press && mode == WRC) Mark(3, -25, cur); return; } double e = Off();
    if (mode == READ) { if (e >= 0) Unlock(); return; }
    if (press) { const Level& r = R(); double a = fabs(e); if (e < -r.edge) { if (r.once) { Lose(e); return; } Mark(3, -25, cur, e); t0 = clock; return; } int q = a <= r.best ? 0 : a <= r.good ? 1 : 2; const int pts[] = { 100, 75, r.guess ? 0 : 50 }; if (q < 2) best = max(best, ++combo); else combo = 0; Mark(q, pts[q] + (q < 2 ? min(combo - 1, 10) * 10 : 0), cur, e); if (q == 2 && r.guess) Guess(n, g[cur]); Unlock(); }
    else if (e > late) { if (R().once) Lose(NONE); else t0 = clock; } // nestihl: kruh se rozbehne znovu, na tezke uz ne
  }
  // Nejista nota: jedna zatacka z casti prijde o dodatky a dvakrat ze tri ma i spatny smer nebo cislo. Cast bez zatacky zustane spravne.
  void Guess(const std::vector<Note>& n, G& q) { std::vector<int> c; for (int i = q.a; i <= q.b; i++) if (TurnOf(n[i].id).side) c.push_back(i); if (c.empty()) return; q.odd = c[rng() % c.size()]; const Note& o = n[q.odd]; Turn t = TurnOf(o.id); q.wrong = rng() % 3 != 0; if (q.wrong) { if (rng() % 2) t.side = -t.side; else { int by = 1 + rng() % 2; if (rng() % 2) by = -by; if (t.deg + by < 1 || t.deg + by > 9) by = -by; t.deg += by; } } q.say = Note{ TurnId(t.side, t.deg), 0, o.d }; q.say.gap = o.gap; q.say.unsure = true; }
  int Wrong() const { int k = 0; for (auto& q : g) k += q.wrong; return k; }
  // Prumerna odchylka prectenych casti; + znamena, ze mackas pozde
  double Average() const { double s = 0; int n = 0; for (auto& x : log) if (x.grade < 3) { s += x.off; n++; } return n ? s / n : 0; }
  // Mista, kde to nesedlo: neprectene, potom nejvetsi odchylky. Kazda cast jen jednou.
  std::vector<Ev> Worst(size_t max_) const { std::vector<Ev> w; for (auto& x : log) { if (x.grade < 2) continue; bool dup = false; for (auto& y : w) if (y.g == x.g) { dup = true; if (x.grade > y.grade) y = x; } if (!dup) w.push_back(x); } auto rank = [&](const Ev& e) { return e.grade == 4 ? 100.0 : e.grade == 2 && g[e.g].wrong ? 70.0 : e.grade == 3 ? 50 + (e.off == NONE ? 9 : min(9.0, fabs(e.off))) : fabs(e.off); }; std::stable_sort(w.begin(), w.end(), [&](const Ev& a, const Ev& b) { return rank(a) > rank(b); }); if (w.size() > max_) w.resize(max_); std::stable_sort(w.begin(), w.end(), [](const Ev& a, const Ev& b) { return a.g < b.g; }); return w; }
  static std::wstring Why(const Ev& e) { if (e.grade == 4) return T(L"nepřečteno"); if (e.off == NONE) return T(L"moc brzy"); wchar_t t[40]; swprintf(t, 40, L"%.1f s ", fabs(e.off)); return Dec(t) + T(e.off < 0 ? L"brzy" : L"pozdě"); }
private:
  void Lose(double e) { Mark(4, -50, cur, e); g[cur].st = 4; readTo = clock + .6; open = cur++; t0 = -1; nextAt = clock + .15; }
  void Unlock() { g[cur].st = 2; readAt = clock; readTo = clock + min(g[cur].read, 4.0); open = cur++; t0 = -1; nextAt = clock + .15; }
  void Mark(int q, int p, int i, double off = NONE) { log.push_back({ i, q, off }); grade = q; gradeAt = clock; cnt[q]++; if (q > 2) combo = 0; score = max(0, score + p * (p > 0 ? R().pay : R().loss) / 100); }
};
