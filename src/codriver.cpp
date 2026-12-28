// Plugin Co-driver: role, spojeni pres LAN nebo VPN, preposilani telemetrie.
// Protokol je stejny jako v aplikaci Co-driver.exe. Do pameti hry zapisuje jen seat.h, a jen kdyz je pokus zapnuty.
#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#include <winsock2.h>
#include <windows.h>
#include <mstcpip.h>
#include <mmsystem.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <mutex>
#include <thread>
#include <atomic>
#include <random>
#include <functional>
#include "rbr.h"
#include "seat.h"
#include "update.h"
#include "report.h"
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "winmm.lib")

#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

static HMODULE g_mod;
enum { DRIVER = 1, CODRIVER = 2, TELE = 664, HEAD = 14 };

class Link {
  SOCKET net = INVALID_SOCKET, game = INVALID_SOCKET; sockaddr_in peer{}; std::thread th; std::atomic<bool> run{ false };
  uint32_t seq = 0, seen = 0; int32_t me = 1, other = 0; ULONGLONG hb = 0;
public:
  static SOCKET Open(u_long ip, u_short port) {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0); if (s == INVALID_SOCKET) return s;
    u_long nb = 1; ioctlsocket(s, FIONBIO, &nb); BOOL off = FALSE; DWORD n = 0; WSAIoctl(s, SIO_UDP_CONNRESET, &off, sizeof off, 0, 0, &n, 0, 0);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = ip; a.sin_port = htons(port);
    if (bind(s, (sockaddr*)&a, sizeof a)) { closesocket(s); return INVALID_SOCKET; } return s;
  }
private:
  void Send(char type, const void* d, int n) {
    char b[HEAD + TELE]; if (n > TELE) return; memcpy(b, "SPJ\x01", 4); b[4] = type; b[5] = (char)role.load(); ++seq; memcpy(b + 6, &me, 4); memcpy(b + 10, &seq, 4); memcpy(b + HEAD, d, n);
    sendto(net, b, HEAD + n, 0, (sockaddr*)&peer, sizeof peer);
  }
  void Loop() {
    timeBeginPeriod(1); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); char b[2048], tele1[TELE]; bool teleNew = false; ULONGLONG tb = 0; uint32_t topSeq = 0;
    while (run) {
      ULONGLONG t = GetTickCount64(); int n;
      if (game != INVALID_SOCKET) { bool got = false; char last[TELE]; for (int k = 0; k < 500 && (n = recv(game, b, sizeof b, 0)) > 0; k++) if (n == TELE) { memcpy(last, b, TELE); got = true; } if (got) { gameHeard = t; memcpy(tele1, last, TELE); teleNew = true; Store(last); } }
      if (teleNew && t - tb > 150) { tb = t; teleNew = false; Send(1, tele1, TELE); } // velka zprava jen pro stranku pluginu, staci par za vterinu
      { Pose p; bool go; { std::lock_guard<std::mutex> l(mx); go = outNew; p = out; outNew = false; } if (go && role == DRIVER) Send(4, &p, sizeof p); }
      { Inputs i; bool go; { std::lock_guard<std::mutex> l(mx); go = inNew; i = inOut; inNew = false; } if (go && role == DRIVER) Send(6, &i, sizeof i); }
      if (lobbyOut && t - lb > 100) { lb = t; LobbyMsg m = lobbyOut(poseTo); Send(5, &m, sizeof m); }
      { SoundMsg q; bool go; { std::lock_guard<std::mutex> l(mx); go = sndNew; q = sndOut; sndNew = false; } if (go && role == DRIVER) Send(8, &q, sizeof q); }
      if (infoOut && t - ib > 200) { ib = t; InfoMsg i = infoOut(poseTo); Send(7, &i, sizeof i); }
      if (t - hb > 500) { hb = t; int64_t v = (int64_t)t; Send(2, &v, 8); }
      for (int k = 0; k < 500; k++) {
        sockaddr_in f{}; int fl = sizeof f; n = recvfrom(net, b, sizeof b, 0, (sockaddr*)&f, &fl); if (n < 0) break;
        if (f.sin_addr.s_addr != peer.sin_addr.s_addr || n < HEAD || memcmp(b, "SPJ\x01", 4)) { rejected++; continue; }
        int32_t id; uint32_t s; memcpy(&id, b + 6, 4); memcpy(&s, b + 10, 4); if (id != other) { topSeq = 0; other = id; seen = seenPose = seenLobby = seenIn = seenInfo = seenSnd = 0; if (onPeer) onPeer(poseTo, true); }
        if (s > topSeq) { if (topSeq) lost += (int)min(s - topSeq - 1, 100000u); topSeq = s; } else if (lost > 0) lost--; msgs++; heard = t; if (onPeer) onPeer(poseTo, false); peerRole = b[5];
        if (b[4] == 2 && n == HEAD + 8) Send(3, b + HEAD, 8);
        else if (b[4] == 3 && n == HEAD + 8) { int64_t v; memcpy(&v, b + HEAD, 8); rtt = (int)(GetTickCount64() - (ULONGLONG)v); }
        else if (b[4] == 4 && n == HEAD + (int)sizeof(Pose) && role == CODRIVER && s > seenPose) { seenPose = s; Pose p; memcpy(&p, b + HEAD, sizeof p); poses++; if (onPose) onPose(poseTo, p); }
        else if (b[4] == 5 && n == HEAD + (int)sizeof(LobbyMsg)) { LobbyMsg m; memcpy(&m, b + HEAD, sizeof m); if (m.ver == 3 && s > seenLobby && onLobby) { seenLobby = s; onLobby(poseTo, m); } }
        else if (b[4] == 6 && n == HEAD + (int)sizeof(Inputs) && role == CODRIVER && s > seenIn) { seenIn = s; Inputs i; memcpy(&i, b + HEAD, sizeof i); if (onInputs) onInputs(poseTo, i); }
        else if (b[4] == 7 && n >= HEAD + (int)sizeof(InfoMsg) && s > seenInfo) { seenInfo = s; InfoMsg i; memcpy(&i, b + HEAD, sizeof i); if (onInfo) onInfo(poseTo, i); }
        else if (b[4] == 8 && n == HEAD + (int)sizeof(SoundMsg) && role == CODRIVER && s > seenSnd) { seenSnd = s; SoundMsg q; memcpy(&q, b + HEAD, sizeof q); if (onSound) onSound(poseTo, q); }
        else if (b[4] == 1 && n == HEAD + TELE && role == CODRIVER && s > seen) { seen = s; received++; Store(b + HEAD); }
      }
      Sleep(3);
    }
    timeEndPeriod(1);
  }
  void Store(const char* d) { std::lock_guard<std::mutex> l(mx); memcpy(tele, d, TELE); }
  std::mutex mx; char tele[TELE]{}; Pose out{}; bool outNew = false; Inputs inOut{}; bool inNew = false; uint32_t seenPose = 0, seenLobby = 0, seenIn = 0, seenInfo = 0, seenSnd = 0; ULONGLONG lb = 0, ib = 0; SoundMsg sndOut{}; bool sndNew = false;
public:
  void (*onPose)(void*, const Pose&) = 0; void (*onInputs)(void*, const Inputs&) = 0; void (*onPeer)(void*, bool) = 0; InfoMsg (*infoOut)(void*) = 0; void (*onInfo)(void*, const InfoMsg&) = 0; void (*onSound)(void*, const SoundMsg&) = 0; void* poseTo = 0; LobbyMsg (*lobbyOut)(void*) = 0; void (*onLobby)(void*, const LobbyMsg&) = 0; std::atomic<int> poses{ 0 };
  void SetPose(const Pose& p) { std::lock_guard<std::mutex> l(mx); out = p; outNew = true; }
  void SetInputs(const Inputs& i) { std::lock_guard<std::mutex> l(mx); inOut = i; inNew = true; }
  void SetSound(const SoundMsg& q) { std::lock_guard<std::mutex> l(mx); sndOut = q; sndNew = true; }
  std::atomic<int> role{ 0 }, peerRole{ 0 }, rtt{ -1 }, received{ 0 }, rejected{ 0 }, msgs{ 0 }, lost{ 0 }; std::atomic<ULONGLONG> heard{ 0 }, gameHeard{ 0 };
  bool Up() const { return run && heard && GetTickCount64() - heard < 3000; }
  bool GameUp() const { return gameHeard && GetTickCount64() - gameHeard < 2000; }
  bool Running() const { return run; }
  void Tele(int& stage, float& dist, float& speed) { std::lock_guard<std::mutex> l(mx); memcpy(&stage, tele + 4, 4); memcpy(&dist, tele + 16, 4); memcpy(&speed, tele + 60, 4); }
  const char* Start(int r, const char* ip, int port, int peerPort, int gamePort) {
    Stop(); u_long a = inet_addr(ip); if (a == INADDR_NONE || a == 0) return "Zadej IP adresu kamarada";
    peer.sin_family = AF_INET; peer.sin_addr.s_addr = a; peer.sin_port = htons((u_short)peerPort);
    net = Open(INADDR_ANY, (u_short)port); if (net == INVALID_SOCKET) return "Port je obsazeny. Zavri aplikaci Co-driver.";
    if (r == DRIVER) { game = Open(htonl(INADDR_LOOPBACK), (u_short)gamePort); }
    std::random_device rd; me = (int32_t)(rd() & 0x7fffffff) | 1; seq = seen = seenPose = seenLobby = seenIn = seenInfo = seenSnd = 0; poses = 0; outNew = inNew = sndNew = false; other = 0; heard = gameHeard = 0; hb = 0; peerRole = 0; rtt = -1; received = rejected = 0; role = r; run = true; th = std::thread(&Link::Loop, this); return "";
  }
  void Stop() { run = false; if (th.joinable()) th.join(); if (net != INVALID_SOCKET) closesocket(net); if (game != INVALID_SOCKET) closesocket(game); net = game = INVALID_SOCKET; role = 0; }
  ~Link() { Stop(); }
};

// Tlacitko pro Pripraven a cteni not: klavesa z ini, X na gamepadu a k tomu tlacitko nastavene na strance
static int g_vk = VK_SPACE; static Input* g_input = 0; static Bind* g_ready = 0;
static std::function<void()> g_rename; static int g_pad = 0; // g_pad: pro jaky ovladac je napis na ceduli
static bool KeyDown() { if (!g_input) return false; bool kb = g_input->front() && g_input->key(g_vk); if (kb) g_input->Keyed(); if (g_input->Pad() != g_pad && g_rename) g_rename(); return kb || g_input->PadX() || (g_ready && g_input->Down(*g_ready)); }

class CoDriver : public IPlugin {  IRBRGame* g; Link link; Seat seat; Update update; std::string packed; int sel = 0, role = CODRIVER, port, peerPort, gamePort; char ip[16]{}; char ini[MAX_PATH]{}; const char* err = ""; const char* note = ""; char say2[140]{}; bool rsfHolds = false, packOk = false;
  void Text(float x, float y, const char* t) { g->WriteText(x, y, t); }
public:
  explicit CoDriver(IRBRGame* game) : g(game) {
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
    GetModuleFileNameA(g_mod, ini, MAX_PATH); if (char* p = strrchr(ini, '.')) strcpy(p, ".ini"); for (int l = 0; l < LANGS; l++) Words::Get().Load(Beside((std::string("-") + g_langCode[l] + ".txt").c_str()).c_str(), l);
    GetPrivateProfileStringA("codriver", "kamarad", "", ip, sizeof ip, ini); role = GetPrivateProfileIntA("codriver", "role", CODRIVER, ini) == DRIVER ? DRIVER : CODRIVER;
    port = GetPrivateProfileIntA("codriver", "port", 6777, ini); peerPort = GetPrivateProfileIntA("codriver", "port_kamarada", 6777, ini); gamePort = GetPrivateProfileIntA("codriver", "port_hry", 6776, ini);
    wchar_t exe[MAX_PATH]{}; GetModuleFileNameW(0, exe, MAX_PATH); if (wchar_t* p = wcsrchr(exe, L'\\')) *p = 0; seat.paper.maps = std::wstring(exe) + L"\\Maps"; { char a[MAX_PATH]{}; GetModuleFileNameA(0, a, MAX_PATH); if (char* q = strrchr(a, '\\')) *q = 0; seat.lobby.Root(a); } seat.netStat = [](void* me, int& got, int& lost) { Link& l = ((CoDriver*)me)->link; got = l.msgs.exchange(0); lost = l.lost.exchange(0); }; update.on = GetPrivateProfileIntA("codriver", "aktualizace", 1, ini) != 0; seat.wheelOn = GetPrivateProfileIntA("codriver", "volant", 0, ini) != 0; seat.vibeOn = GetPrivateProfileIntA("codriver", "vibrace", 0, ini) != 0; seat.paper.brief = !GetPrivateProfileIntA("notysek", "plne", 0, ini); seat.paper.calls.mode = std::min(2, std::max(0, (int)GetPrivateProfileIntA("notysek", "rezim", 2, ini))); { int l = GetPrivateProfileIntA("notysek", "obtiznost", 1, ini); seat.paper.calls.level = l < 0 || l >= Calls::LEVELS ? 1 : l; } g_vk = std::min(254, std::max(1, (int)GetPrivateProfileIntA("notysek", "klavesa", VK_SPACE, ini))); { char v[8]; GetPrivateProfileStringA("vzhled", "jazyk", "", v, sizeof v, ini); int l = -1; for (int i = 0; i < LANGS; i++) if (!_stricmp(v, g_langCode[i])) l = i; if (l < 0) l = 1; g_lang = l; /* vychozi je anglictina */ auto num = [&](const char* k, int top) { int x = GetPrivateProfileIntA("vzhled", k, 0, ini); return x < 0 || x > top ? 0 : x; }; seat.paper.source = num("noty", 2); g_turns = (int)GetPrivateProfileIntA("vzhled", "stupnice", -1, ini) < 0 ? (num("zatacky", 2) == 1 ? 3 : num("zatacky", 2) == 2 ? 1 : 0) : num("stupnice", 3); /* do verze 33: 1 obracena cisla, 2 nazvy, ktere nahradila stupnice z WRC */ g_order = num("poradi", 1); } seat.keyDown = &KeyDown; g_input = &seat.input; g_rename = [this] { NameKey(); }; g_ready = &seat.tune.ready; seat.sendScore = this; seat.onScore = [](void* me, int track, const Calls& c) { ((CoDriver*)me)->Score(track, c); }; seat.pad.show = GetPrivateProfileIntA("codriver", "vstupy", 1, ini) != 0; { char v[64]; GetPrivateProfileStringA("notysek", "predstih", "5", v, sizeof v, ini); for (char* c = v; *c; c++) if (*c == ',') *c = '.'; float x = (float)atof(v); seat.paper.lead = x > 0 ? std::min(10.f, std::max(1.f, x)) : 5.f; GetPrivateProfileStringA("notysek", "driv", "k33", v, sizeof v, ini); if (Bind b = Bind::Parse(v); b.kind) seat.tune.early = b; GetPrivateProfileStringA("notysek", "pozdeji", "k34", v, sizeof v, ini); if (Bind b = Bind::Parse(v); b.kind) seat.tune.later = b; GetPrivateProfileStringA("notysek", "pripraven", "", v, sizeof v, ini); seat.tune.ready = Bind::Parse(v); NameKey(); } seat.sound.on = GetPrivateProfileIntA("codriver", "motor", 1, ini) != 0; seat.onLead = [](void* me, float l) { char v[16]; sprintf(v, "%.1f", l); WritePrivateProfileStringA("notysek", "predstih", v, ((CoDriver*)me)->ini); }; seat.paper.scale = std::min(160, std::max(50, (int)GetPrivateProfileIntA("notysek", "velikost", 100, ini))) / 100.f;
  }
  ~CoDriver() override { g_rename = nullptr; g_input = 0; g_ready = 0; seat.input.Stop(); seat.LiveOff(); seat.Stop(); link.Stop(); WSACleanup(); }
  const char* GetName() override { return "Co-driver"; }
  // Hlavni stranka: 0 role, 1 adresa, 2 pripojit, 3 notysek, 4 driv / pozdeji, 5 pripraven, 6 nastaveni
  enum { ROWS = 7, SETS = 12 }; bool settings = false; int set = 0;
  void Row(int i, const char* name, const std::string& v) { char t[200]; snprintf(t, sizeof t, v.empty() ? "%s" : "%s:  %s", A(name), v.c_str()); Text(60, 98.f + 22 * i, t); }
  static std::string Pick(const std::string& v) { return "< " + v + " >"; }
  static std::string OnOff(bool b) { return A(b ? "ZAPNUTO" : "vypnuto"); }
  void DrawFrontEndPage() override {
    char t[260]; ULONGLONG now = GetTickCount64(); if (now - pageAt > 1000) settings = false; seat.input.Start(); pageAt = now; seat.pageAt = seat.clock(); update.Start(); g->SetMenuColor(0); g->DrawFlatBox(0, 0, 640, 480);
    g->SetFont(3); g->SetMenuColor(4); { std::string h = settings ? A("Nastaveni") : "CO-DRIVER " + std::to_string(VERZE); for (char& c : h) c = (char)toupper((unsigned char)c); Text(60, 50, h.c_str()); } // velke pismo hry ma jen velka pismena
    g->SetMenuColor(1); g->DrawSelection(0, 98.0f + (settings ? set : sel) * 22, 500); g->SetFont(1); g->SetMenuColor(3); if (settings) { DrawSettings(); return; }
    Row(0, "Role", Pick(A(role == DRIVER ? "Ridic" : "Spolujezdec"))); Row(1, "Adresa kamarada", std::string(ip) + (sel == 1 && !link.Running() ? "_" : " ")); Row(2, link.Running() ? "Odpojit" : "Pripojit", ""); static const char* nm[] = { "vypnuto", "jen cteni", "jako WRC (tlacitko)" }; Row(3, "Notysek", Pick(A(nm[seat.paper.calls.mode])));
    if (learn) { Bind b; if (GetTickCount64() - learnAt > 15000) EndLearn(); else if (seat.input.Learn(b)) { learnAt = GetTickCount64(); if (learn == 1) { newEarly = b; learn = 2; } else if (learn == 3) { seat.tune.ready = b; WritePrivateProfileStringA("notysek", "pripraven", b.Save().c_str(), ini); NameKey(); EndLearn(); } else if (!(b == newEarly)) { seat.tune.early = newEarly; seat.tune.later = b; WritePrivateProfileStringA("notysek", "driv", newEarly.Save().c_str(), ini); WritePrivateProfileStringA("notysek", "pozdeji", b.Save().c_str(), ini); EndLearn(); } } }
    if (learn == 1 || learn == 2) Row(4, learn == 1 ? ">> Stiskni tlacitko pro noty DRIV" : ">> Stiskni tlacitko pro noty POZDEJI", ""); else Row(4, "Noty driv / pozdeji", Fold(BindText(seat.tune.early)) + " / " + Fold(BindText(seat.tune.later)));
    if (learn == 3) Row(5, ">> Stiskni tlacitko pro PRIPRAVEN a cteni not", ""); else Row(5, "Pripraven / cteni not", Own() ? Fold(BindText(seat.tune.ready)) : Fold(T(L"mezerník")) + (seat.input.Pad() == 1 ? " / X" : seat.input.Pad() == 2 ? " / A" : "")); Row(6, "Nastaveni", ""); g->SetFont(0);
    if (int v = link.Up() ? seat.tune.Version(seat.clock()) : 0) { g->SetColor(1, .45f, .35f, 1); Text(60, 400, A(v == 1 ? "POZOR: kamarad ma starsi verzi pluginu, posli mu svuj Co-driver.dll" : "POZOR: kamarad ma novejsi verzi pluginu, vezmi si od nej Co-driver.dll")); g->SetMenuColor(3); }
    if (int v = update.Newer(VERZE)) { g->SetColor(.45f, 1, .5f, 1); snprintf(t, sizeof t, A("Je nova verze %d: github.com/%s"), v, CO_DRIVER_REPO); Text(60, 384, t); g->SetMenuColor(3); }
    if (*seat.status || *note) { snprintf(t, sizeof t, "3D: %s", A(*note ? note : seat.status)); Text(60, 320, t); }
    if (seat.netN >= 0) { snprintf(t, sizeof t, A("Spojeni v posledni jizde: %d vypadku, nejdelsi %.0f ms, rezerva az %.0f ms"), seat.netN, seat.netLong, seat.netMost); Text(60, 304, t); }
    if (sel == 1) Text(60, 416, A("Sipka vlevo: smazat znak    Sipka vpravo: vlozit ze schranky"));
    if (*err) { g->SetColor(1, .45f, .35f, 1); Text(60, 272, A(err)); }
    else if (link.Running()) {
      if (!link.Up()) strcpy(t, A("Cekam na kamarada...")); else if (link.peerRole == link.role) strcpy(t, A("Oba mate stejnou roli, jeden ji zmente")); else snprintf(t, sizeof t, A("Kamarad pripojen, odezva %d ms"), link.rtt < 0 ? 0 : link.rtt.load()); Text(60, 272, t);
      int s; float d, v; link.Tele(s, d, v);
      if (link.role == CODRIVER && link.received && !link.poses) { sprintf(t, "%s: %d, %.0f m, %.0f km/h", A("Ridic"), s, d, v); Text(60, 288, t); }
      LobbyMsg h; if (link.role == DRIVER && link.Up()) Text(60, 288, A(rsfHolds ? "Spust zkousku v RSF, spolujezdci se ukaze, co ma vybrat" : "V RSF zapni pauzu odpoctu (pausecountdown), pak odstartujes zapalovanim")); else if (link.poses && link.Up() && seat.lobby.Peer(h, seat.clock())) { if (Lobby::OnStage(h.mode) && h.run > 0) { snprintf(say2, sizeof say2, "%s%s", A("Ridic jede "), seat.lobby.TrackName(h.track).c_str()); Text(60, 288, say2); } else Text(60, 288, A("Pockej, az ridic spusti zkousku. Pak otevri Practice a dej Start Stage.")); };
    }
    if (sel == 5 && !learn) { snprintf(t, sizeof t, "%s  %s", A("Enter: zmenit. Mezernik funguje porad.   Zkouska:"), KeyDown() ? A("STISKNUTO") : "-"); Text(60, 416, t); }
    if (learn) Text(60, 416, A("Nabidka je zamcena. Klavesa, tlacitko na volantu nebo ovladaci. Po 15 s se to zrusi.")); else if (sel == 4) Text(60, 416, A("Enter: zmenit tlacitka. Za jizdy s nimi posunes noty o pul sekundy."));
    if (ride.on) { // sklada se az tady, aby se po zmene jazyka hned prelozil
      snprintf(t, sizeof t, A("Posledni jizda: %d bodu   (rekord %d)"), ride.score, ride.top); { size_t n = strlen(t); snprintf(t + n, sizeof t - n, "  %s", Fold(T(Calls::LevelName(ride.level))).c_str()); } if (ride.rec) strcat(t, A("  NOVY REKORD")); Text(60, 336, t); snprintf(t, sizeof t, Calls::Rule(ride.level).guess ? A("Vyborne %d, velmi dobre %d, nejiste %d, spatny cas %d, neprecteno %d, combo %d") : A("Vyborne %d, velmi dobre %d, dobre %d, spatny cas %d, neprecteno %d, combo %d"), ride.cnt[0], ride.cnt[1], ride.cnt[2], ride.cnt[3], ride.cnt[4], ride.best); Text(60, 352, t);
      std::string w = A(ride.bad.empty() ? "Vsechno sedelo" : "Nesedelo:"); for (int m : ride.bad) w += "  " + std::to_string(m) + " m"; if (!ride.bad.empty()) w += A("   (cely seznam je v Co-driver-souhrn.txt)"); Text(60, 368, w.c_str()); }
    Text(60, 440, A("Sipky: vyber a zmena    Cisla: adresa    Enter: potvrdit"));
  }
  // Nastaveni: 0 jazyk, 1 zdroj not, 2 zatacky, 3 poradi, 4 zneni, 5 velikost, 6 ukazatele, 7 motor, 8 obtiznost, 9 hlidani novych verzi, 10 zabalit zaznamy, 11 zpet
  // Ukazka projde stejnym zkracenim jako skutecne noty, takze ukaze i rozdil mezi kratkymi a plnymi
  std::string Example() const { std::vector<Note> n(6); n[0].id = 21; n[1] = { TurnId(-1, 2), 0, 100 }; n[1].gap = 60; n[2] = { TurnId(1, 5), 4, 160 }; n[2].to = 7; n[2].post = L"na dvě části, sloupek venku"; n[3] = { TurnId(-1, 8), 32, 220 }; n[3].gap = 0; n[4] = { TurnId(1, 9), 0, 230 }; n[5].id = 22; n[5].d = 900; if (seat.paper.brief) n = Brief(n); return Fold(Paper::Line(n, 1, (int)n.size() - 2)); }
  void DrawSettings() {
    char t[260]; static const char* src[] = { "moje, pak Luppis", "Luppis", "oficialni" }; static const char* tn[] = { "cisla (9 = nejostrejsi)", "WRC: Fl 6 5 4 3 Sq 2 Hp Ac", "WRC: Fl 1 2 3 4 Sq 5 Hp Ac", "obracena cisla (1 = nejostrejsi)" }; int hold = g_order; std::string d[2]; for (int i = 0; i < 2; i++) { g_order = i; Note n{ TurnId(-1, 5), 0, 0 }; d[i] = Fold(ShortOf(n)); } g_order = hold;
    Row(0, "Jazyk", Pick(Fold(g_langName[g_lang]))); Row(1, "Odkud brat noty", Pick(A(src[seat.paper.source]))); Row(2, "Zatacky", Pick(A(tn[g_turns]))); Row(3, "Poradi", Pick(d[g_order])); Row(4, "Zneni not", Pick(A(seat.paper.brief ? "kratke" : "plne"))); Row(5, "Velikost notysku", Pick(std::to_string((int)(seat.paper.scale * 100 + .5f)))); Row(6, "Ukazatele podle ridice", Pick(OnOff(seat.pad.show))); Row(7, "Motor podle ridice", Pick(OnOff(seat.sound.on))); Row(8, "Obtiznost", Pick(Fold(T(Calls::LevelName(seat.paper.calls.level))))); Row(9, "Hlidat nove verze", Pick(OnOff(update.on))); Row(10, "Zabalit zaznamy pro nahlaseni chyby", ""); Row(11, "Zpet", "");
    g->SetFont(0); snprintf(t, sizeof t, "%s  %s", A("Ukazka:"), Example().c_str()); Text(60, 372, t);
    if (set == 9) Text(60, 416, A("Zepta se GitHubu na cislo posledni verze. Nic nestahuje ani neposila."));
    if (set == 10) { if (packed.empty()) Text(60, 416, A("Enter: ulozi zaznamy do jednoho souboru. Adresa kamarada v nem neni.")); else { snprintf(t, sizeof t, "%s %s", A(packOk ? "Hotovo:" : "Nejde ulozit:"), packed.c_str()); Text(60, 416, t); } }
    if (set == 8) { static const char* h[] = { "Sirsi zelena, dalsi notu vidis predem, chyby nic nestoji.", "Zluta = nejista nota, muze byt falesna. Kdyz mines, kruh jede znovu.", "Uzsi zelena, rychlejsi rucicka. Kdyz mines, notu uz nezjistis.", "Nejuzsi zelena, nejrychlejsi rucicka, dvojnasobny trest za chybu." }; Text(60, 416, A(h[seat.paper.calls.level])); }
    if (set == 1) Text(60, 416, A("Vlastni noty se hledaji v NGPCarMenu\\MyPacenotes. Kdyz chybi, vezmou se dalsi v poradi.")); Text(60, 440, A("Sipky: vyber a zmena    Enter: potvrdit"));
  }
  std::string Beside(const char* end) const { std::string s = ini; size_t p = s.rfind('.'); return s.substr(0, p) + end; }
  // Zaznamy poslednich jizd, nastaveni bez adresy a co ve hre bezi
  void Pack() {
    Report z; std::string s, all; char t[400]; OSVERSIONINFOW w{ sizeof w }; if (auto f = (LONG(WINAPI*)(OSVERSIONINFOW*))GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion")) f(&w); Pose me{}; (void)me;
    sprintf(t, "Co-driver %d (sit %d)\r\nWindows %lu.%lu.%lu\r\nrole %d, jazyk %s, rezim notysku %d, obtiznost %d\r\nobraz %d\r\nvypadku %d, nejdelsi %.0f ms, rezerva %.0f ms\r\n\r\n", VERZE, BUILD, w.dwMajorVersion, w.dwMinorVersion, w.dwBuildNumber, role, g_langCode[g_lang], seat.paper.calls.mode, seat.paper.calls.level, LayerMod(), seat.netN, seat.netLong, seat.netMost); all = t;
    HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId()); MODULEENTRY32W m{ sizeof m }; if (h != INVALID_HANDLE_VALUE) { std::wstring game = seat.paper.maps.substr(0, seat.paper.maps.rfind(L'\\')); for (BOOL ok = Module32FirstW(h, &m); ok; ok = Module32NextW(h, &m)) if (!_wcsnicmp(m.szExePath, game.c_str(), game.size())) { IMAGE_DOS_HEADER* d = (IMAGE_DOS_HEADER*)m.modBaseAddr; sprintf(t, "%s  %08lX  %lu\r\n", Fold(m.szModule).c_str(), ((IMAGE_NT_HEADERS32*)(m.modBaseAddr + d->e_lfanew))->FileHeader.TimeDateStamp, m.modBaseSize); all += t; } CloseHandle(h); }
    z.Add("info.txt", all); static const char* end[] = { ".ini", "-start.csv", "-zive.csv", "-souhrn.txt" }; for (auto e : end) if (Report::Read(Beside(e), s)) z.Add(std::string("Co-driver") + e, Report::Hide(s));
    std::string f = Beside("-zaznamy.zip"); packOk = z.Save(f.c_str()); size_t p = f.rfind('\\'); p = p == f.npos || !p ? f.npos : f.rfind('\\', p - 1); packed = p == f.npos ? f : f.substr(p + 1);
  }
  void Save(const char* sec, const char* key, int v) { char t[12]; sprintf(t, "%d", v); WritePrivateProfileStringA(sec, key, t, ini); }
  // Zmena jednoho radku nastaveni o krok d
  void Change(int row, int d) {
    auto turn = [&](int v, int n) { return (v + d + n) % n; }; Paper& p = seat.paper; switch (row) {
      case 0: g_lang = turn(g_lang, LANGS); WritePrivateProfileStringA("vzhled", "jazyk", g_langCode[g_lang], ini); NameKey(); break;
      case 1: p.source = turn(p.source, 3); Save("vzhled", "noty", p.source); break; case 2: g_turns = turn(g_turns, 4); Save("vzhled", "stupnice", g_turns); break; case 3: g_order = turn(g_order, 2); Save("vzhled", "poradi", g_order); break;
      case 4: p.brief = !p.brief; Save("notysek", "plne", !p.brief); break; case 5: { int v = std::min(160, std::max(50, (int)(p.scale * 100 + .5f) + 10 * d)); p.scale = v / 100.f; Save("notysek", "velikost", v); return; }
      case 6: seat.pad.show = !seat.pad.show; Save("codriver", "vstupy", seat.pad.show); return; case 7: seat.sound.on = !seat.sound.on; Save("codriver", "motor", seat.sound.on); return; case 8: p.calls.level = turn(p.calls.level, Calls::LEVELS); Save("notysek", "obtiznost", p.calls.level); break; case 9: update.on = !update.on; Save("codriver", "aktualizace", update.on); return; case 10: return; default: return; } p.Reload(); }
  void SettingsKeys(bool up, bool down, bool left, bool right, bool select) {
    if (up) set = (set + SETS - 1) % SETS; if (down) set = (set + 1) % SETS; if (up || down) packed.clear(); if (set == 11) { if (select || left) settings = false; return; } if (set == 10) { if (select) Pack(); return; }
    if (left || right || select) Change(set, left ? -1 : 1); }
  void DrawResultsUI() override {}
  void HandleFrontEndEvents(char k, bool up, bool down, bool left, bool right, bool select) override {
    // Pri nastavovani tlacitek a chvili po nem se nabidka nehybe, i kdyz je na volantu to same tlacitko pro pohyb v menu
    ULONGLONG now = GetTickCount64(); if (learn && now - pageAt > 1000) EndLearn(); if (learn || now < lockTo) return;
    if (settings) { SettingsKeys(up, down, left, right, select); return; }
    if (up) sel = (sel + ROWS - 1) % ROWS; if (down) sel = (sel + 1) % ROWS; if (sel == 6) { if (select || right) { settings = true; set = 0; err = ""; } return; }
    if ((sel == 4 || sel == 5) && select) { learn = sel == 4 ? 1 : 3; learnAt = now; seat.input.Arm(); return; }
    if (!link.Running()) {
      if (sel == 0 && (left || right || select)) { role = role == DRIVER ? CODRIVER : DRIVER; err = ""; }
      if (sel == 1) { size_t n = strlen(ip); if (left && n) ip[n - 1] = 0; else if (right) Paste(); else if (((k >= '0' && k <= '9') || k == '.') && n < 15) { ip[n] = k; ip[n + 1] = 0; } }
    }
    if (sel == 3 && (left || right)) { int& m = seat.paper.calls.mode; m = (m + (left ? 2 : 1)) % 3; char v[4]; sprintf(v, "%d", m); WritePrivateProfileStringA("notysek", "rezim", v, ini); return; }
    if (sel == 2 && select) {
      if (link.Running()) { seat.LiveOff(); link.Stop(); err = ""; return; }
      seat.input.Start(); link.onPose = [](void* s, const Pose& p) { Seat* x = (Seat*)s; x->follow.Push(p, x->clock()); }; link.onInputs = [](void* s, const Inputs& i) { Seat* x = (Seat*)s; x->pad.Push(i, x->clock()); }; seat.sendIn = [](void* l, const Inputs& i) { ((Link*)l)->SetInputs(i); }; seat.sendSound = [](void* l, const SoundMsg& q) { ((Link*)l)->SetSound(q); }; link.onSound = [](void* s, const SoundMsg& q) { Seat* x = (Seat*)s; x->sound.Push(q, x->clock()); }; link.infoOut = [](void* s) { return ((Seat*)s)->tune.Out(); }; link.onInfo = [](void* s, const InfoMsg& i) { Seat* x = (Seat*)s; x->tune.Receive(i, x->clock()); }; link.onPeer = [](void* s, bool fresh) { Seat* x = (Seat*)s; if (fresh) x->tune.NewPeer(); x->tune.Heard(x->clock()); };
      link.poseTo = &seat; seat.lobby.rtt = &link.rtt; link.lobbyOut = [](void* s) { return ((Seat*)s)->lobby.Out(); }; link.onLobby = [](void* s, const LobbyMsg& m) { Seat* x = (Seat*)s; x->lobby.Receive(m, x->clock()); }; rsfHolds = seat.lobby.RsfHolds(); err = link.Start(role, ip, port, peerPort, gamePort);
      if (!*err) { char p[MAX_PATH]; strcpy(p, ini); if (char* e = strrchr(p, '.')) strcpy(e, "-zive.csv"); strcpy(seat.lobbyPath, ini); if (char* e = strrchr(seat.lobbyPath, '.')) strcpy(e, "-start.csv"); const char* w = seat.Live(role, [](void* l, const Pose& p) { ((Link*)l)->SetPose(p); }, &link, p); if (*w) note = w; else note = ""; }
      if (!*err) { WritePrivateProfileStringA("codriver", "kamarad", ip, ini); WritePrivateProfileStringA("codriver", "role", role == DRIVER ? "1" : "2", ini); }
    }
  }
  void TickFrontEndPage(float) override {}
  // Vlozi ze schranky jen platnou IPv4 adresu
  void Paste() {
    if (!OpenClipboard(0)) return; char t[32]{};
    if (HANDLE h = GetClipboardData(CF_TEXT)) if (const char* p = (const char*)GlobalLock(h)) { strncpy(t, p, 31); GlobalUnlock(h); }
    CloseClipboard(); int a, b, c, d; if (sscanf(t, " %d.%d.%d.%d", &a, &b, &c, &d) == 4 && (a | b | c | d) >= 0 && a < 256 && b < 256 && c < 256 && d < 256) sprintf(ip, "%d.%d.%d.%d", a, b, c, d);
  }
  int learn = 0; Bind newEarly; ULONGLONG learnAt = 0, lockTo = 0, pageAt = 0; wchar_t keyName[40]{};
  void EndLearn() { learn = 0; lockTo = GetTickCount64() + 600; seat.input.Rest(); }
  static std::wstring BindText(const Bind& b) { if (b.kind == 1 && b.num == VK_SPACE) return T(L"mezerník"); if (b.kind == 2) { static const wchar_t* ps[] = { L"Square", L"✕", L"Circle", L"Triangle", L"L1", L"R1", L"L2", L"R2", L"Create", L"Options", L"L3", L"R3", L"PS", L"Touchpad" }; static const wchar_t* h[] = { L"křížek nahoru", L"křížek vpravo", L"křížek dolů", L"křížek vlevo" }; return b.num >= 200 ? T(h[b.num - 200]) : !b.dev.compare(0, 8, "50530000") && b.num < 14 ? ps[b.num] : F(L"tlačítko %d", b.num + 1); } if (b.kind == 1 && b.num != VK_PRIOR && b.num != VK_NEXT) { wchar_t n[40]; if (GetKeyNameTextW(MapVirtualKeyW(b.num, 0) << 16, n, 40)) return n; } std::string s = b.Name(); return std::wstring(s.begin(), s.end()); }
  bool Own() const { const Bind& b = seat.tune.ready; return b.kind && !(b.kind == 1 && b.num == VK_SPACE); } // hrac si nastavil vlastni tlacitko
  // Napis na ceduli a v kruhu: vlastni tlacitko, jinak podle ovladace (✕ nebo A), jinak klavesa
  void NameKey() { g_pad = seat.input.Pad(); std::wstring n = Own() ? BindText(seat.tune.ready) : g_pad ? std::wstring(g_pad == 1 ? L"✕" : L"A") : BindText(Bind::Parse(("k" + std::to_string(g_vk)).c_str())); wcsncpy(keyName, n.c_str(), 39); CharUpperW(keyName); seat.paper.key = keyName; seat.lobby.key = keyName; }
  struct { bool on = false, rec = false; int level = 1, score = 0, top = 0, best = 0, cnt[5]{}; std::vector<int> bad; } ride;
  void Score(int track, const Calls& c) { char k[32], v[24]; if (c.level == 1) sprintf(k, "trat%d", track); else sprintf(k, "trat%d-%d", track, c.level); /* kazda obtiznost ma svuj rekord, puvodni plati pro normalni */ ride.level = c.level; int top = GetPrivateProfileIntA("rekordy", k, 0, ini); bool rec = c.score > top; if (rec) { sprintf(v, "%d", c.score); WritePrivateProfileStringA("rekordy", k, v, ini); } ride.on = true; ride.rec = rec; ride.score = c.score; ride.top = rec ? c.score : top; ride.best = c.best; for (int i = 0; i < 5; i++) ride.cnt[i] = c.cnt[i];
    auto w = c.Worst(3); ride.bad.clear(); for (auto& e : w) ride.bad.push_back((int)seat.paper.notes[c.g[e.g].a].d);
    char p[MAX_PATH]; strcpy(p, ini); if (char* q = strrchr(p, '.')) strcpy(q, "-souhrn.txt"); std::wstring s = seat.paper.Summary(StageNameOf(track)); std::string u(s.size() * 3 + 1, 0); int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &u[0], (int)u.size(), 0, 0); if (FILE* f = fopen(p, "wb")) { fwrite("\xEF\xBB\xBF", 1, 3, f); fwrite(u.data(), 1, n, f); fclose(f); } }
  std::wstring StageNameOf(int track) { std::wstring n = StageName(seat.paper.maps.substr(0, seat.paper.maps.rfind(L'\\')), track); return n.empty() ? T(L"Trať ") + std::to_wstring(track) : n; }
  void StageStarted(int, const char*, bool) override {}
  void HandleResults(float, float, float, const char*) override {}
  void CheckPoint(float, int, const char*) override {}
};
extern "C" __declspec(dllexport) IPlugin* __cdecl RBR_CreatePlugin(IRBRGame* g) { return new CoDriver(g); }
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID) { if (r == DLL_PROCESS_ATTACH) { g_mod = h; DisableThreadLibraryCalls(h); } return TRUE; }
