#pragma once
// Zabali zaznamy do jednoho souboru, ktery jde poslat pri hlaseni chyby. Adresa kamarada se vynecha. ZIP bez komprese.
#include <windows.h>
#include <tlhelp32.h>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
class Report {
  struct E { std::string name; uint32_t crc, size, at; }; std::vector<E> list; std::string out;
  static uint32_t Crc(const std::string& s) { uint32_t c = ~0u; for (unsigned char b : s) { c ^= b; for (int i = 0; i < 8; i++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); } return ~c; }
  void N(uint32_t v, int bytes) { for (int i = 0; i < bytes; i++) out += (char)(v >> 8 * i); }
  void Head(const E& e) { N(20, 2); N(0x800, 2); N(0, 2); N(0, 2); N(0x5C21, 2); N(e.crc, 4); N(e.size, 4); N(e.size, 4); N((uint32_t)e.name.size(), 2); N(0, 2); }
public:
  void Add(const std::string& name, const std::string& data) { E e{ name, Crc(data), (uint32_t)data.size(), (uint32_t)out.size() }; N(0x04034B50, 4); Head(e); out += name; out += data; list.push_back(e); }
  bool Save(const char* file) { uint32_t at = (uint32_t)out.size(); for (auto& e : list) { N(0x02014B50, 4); N(20, 2); Head(e); N(0, 2); N(0, 2); N(0, 2); N(0, 4); N(e.at, 4); out += e.name; } uint32_t len = (uint32_t)out.size() - at; N(0x06054B50, 4); N(0, 4); N((uint32_t)list.size(), 2); N((uint32_t)list.size(), 2); N(len, 4); N(at, 4); N(0, 2); FILE* f = fopen(file, "wb"); if (!f) return false; bool ok = fwrite(out.data(), 1, out.size(), f) == out.size(); return !fclose(f) && ok; }
  // Cely soubor, u velkeho zacatek a konec
  static bool Read(const std::string& f, std::string& s, long top = 3000000) { FILE* i = fopen(f.c_str(), "rb"); if (!i) return false; fseek(i, 0, SEEK_END); long n = ftell(i); fseek(i, 0, SEEK_SET); auto get = [&](long k) { std::string b(k, 0); b.resize(fread(&b[0], 1, k, i)); s += b; }; s.clear(); if (n <= top) get(n > 0 ? n : 0); else { get(top / 10); s += "\n...\n"; fseek(i, n - top * 9 / 10, SEEK_SET); get(top * 9 / 10); } fclose(i); return true; }
  // Kazda IPv4 adresa krome 127.* se nahradi
  static std::string Hide(const std::string& s) { std::string r; for (size_t i = 0; i < s.size();) { size_t j = i; int part = 0; if (isdigit((unsigned char)s[i]) && (!i || !(isdigit((unsigned char)s[i - 1]) || s[i - 1] == '.'))) for (;;) { size_t k = j; while (k < s.size() && k - j < 3 && isdigit((unsigned char)s[k])) k++; if (k == j) { part = 0; break; } part++; j = k; if (part == 4) break; if (j >= s.size() || s[j] != '.') { part = 0; break; } j++; } if (part == 4 && (j >= s.size() || !(isdigit((unsigned char)s[j]) || (s[j] == '.' && j + 1 < s.size() && isdigit((unsigned char)s[j + 1]))))) { r += s.compare(i, 4, "127.") ? "x.x.x.x" : s.substr(i, j - i); i = j; } else r += s[i++]; } return r; }
};
