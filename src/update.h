#pragma once
// Jednou za spusteni hry se zepta GitHubu na cislo posledniho vydani. Nic nestahuje ani neposila, jen ukaze zpravu. Vypina se v nastaveni.
#include <windows.h>
#include <winhttp.h>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#pragma comment(lib, "winhttp.lib")
#define CO_DRIVER_REPO "gogsek/rbr-co-driver"
#ifndef CO_DRIVER_HOST
#define CO_DRIVER_HOST L"api.github.com"
#endif
class Update {
  // Vlakno ma vlastni kopii vseho a nikdo na nej neceka: kdyz server mlci, hra se ukonci hned
  struct Job { std::wstring host, path; int port; bool tls; std::atomic<int> found{ 0 }; std::atomic<bool> done{ false }; }; std::shared_ptr<Job> job;
  static void Run(std::shared_ptr<Job> j) {
    std::string body; if (HINTERNET s = WinHttpOpen(L"Co-driver", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, 0, 0, 0)) { WinHttpSetTimeouts(s, 5000, 5000, 5000, 5000);
      HINTERNET c = WinHttpConnect(s, j->host.c_str(), (INTERNET_PORT)j->port, 0), r = c ? WinHttpOpenRequest(c, L"GET", j->path.c_str(), 0, 0, 0, j->tls ? WINHTTP_FLAG_SECURE : 0) : 0;
      if (r && WinHttpSendRequest(r, L"Accept: application/vnd.github+json\r\n", (DWORD)-1, 0, 0, 0, 0) && WinHttpReceiveResponse(r, 0)) { DWORD code = 0, n = sizeof code; WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, 0, &code, &n, 0); char b[4096]; DWORD k; if (code == 200) while (body.size() < 262144 && WinHttpReadData(r, b, sizeof b, &k) && k) body.append(b, k); }
      if (r) WinHttpCloseHandle(r); if (c) WinHttpCloseHandle(c); WinHttpCloseHandle(s); }
    j->found = Number(body); j->done = true;
  }
public:
  std::wstring host = CO_DRIVER_HOST, path = L"/repos/" CO_DRIVER_REPO "/releases/latest"; int port = 443; bool tls = true, on = true;
  // Z odpovedi vezme cislo z "tag_name":"v38"
  static int Number(const std::string& s) { size_t a = s.find("\"tag_name\""); if (a == s.npos) return 0; a = s.find(':', a); if (a == s.npos) return 0; a = s.find('"', a); if (a == s.npos) return 0; if (++a < s.size() && (s[a] == 'v' || s[a] == 'V')) a++; int v = 0, d = 0; for (; a < s.size() && isdigit((unsigned char)s[a]) && d < 6; a++, d++) v = v * 10 + s[a] - '0'; return v; }
  void Start() { if (!on || job) return; HMODULE me; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCSTR)&Update::Run, &me); /* plugin zustane v pameti, dokud vlakno bezi */
    auto j = std::make_shared<Job>(); j->host = host; j->path = path; j->port = port; j->tls = tls; job = j; try { std::thread(&Update::Run, j).detach(); } catch (...) { j->done = true; } }
  bool Asked() const { return !!job; }
  bool Done() const { return job && job->done; }
  int Newer(int mine) const { int f = job ? job->found.load() : 0; return on && f > mine ? f : 0; }
};
