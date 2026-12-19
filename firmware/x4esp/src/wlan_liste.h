// Gespeicherte WLAN-Netze, das erste hat Vorrang. Ohne Arduino-Abhängigkeit, Test: test_host/.
#pragma once
#include <stdint.h>
#include <string.h>
#include <string>

namespace wlanl {
constexpr int MAX = 4;
struct Netz {
  char ssid[33], pw[65];
};
struct Liste {
  uint8_t n;
  Netz netz[MAX];
};
// "" = ok, sonst Grund
inline const char *pruefe(const char *ssid, const char *pw) {
  size_t s = strlen(ssid), p = strlen(pw);
  if (!s || s > 32) return "Netzname: 1 bis 32 Zeichen";
  if (p && (p < 8 || p > 63)) return "WLAN-Passwort: 8 bis 63 Zeichen, leer nur bei offenen Netzen";
  return "";
}
inline Netz netz(const char *ssid, const char *pw) {
  Netz x = {};
  strncpy(x.ssid, ssid, sizeof(x.ssid) - 1);
  strncpy(x.pw, pw, sizeof(x.pw) - 1);
  return x;
}
inline int suche(const Liste &l, const char *ssid) {
  for (int i = 0; i < l.n; i++)
    if (!strcmp(l.netz[i].ssid, ssid)) return i;
  return -1;
}
inline void loesche(Liste &l, int i) {
  if (i < 0 || i >= l.n) return;
  for (; i + 1 < l.n; i++) l.netz[i] = l.netz[i + 1];
  l.netz[--l.n] = {};
}
// Nach vorn; ein gleichnamiger Eintrag wird ersetzt, bei voller Liste fällt der letzte weg
inline void vorn(Liste &l, Netz x) {   // x als Kopie: darf aus der Liste selbst stammen
  int i = suche(l, x.ssid);
  loesche(l, i >= 0 ? i : l.n == MAX ? MAX - 1 : -1);
  for (int k = l.n; k > 0; k--) l.netz[k] = l.netz[k - 1];
  l.netz[0] = x;
  l.n++;
}
inline bool gueltig(const Liste &l) {   // aus dem NVS gelesen
  if (l.n > MAX) return false;
  for (int i = 0; i < l.n; i++)
    if (!memchr(l.netz[i].ssid, 0, sizeof(l.netz[i].ssid)) || !memchr(l.netz[i].pw, 0, sizeof(l.netz[i].pw)) || *pruefe(l.netz[i].ssid, l.netz[i].pw)) return false;
  return true;
}
// Darf eine Anfrage alles, oder nur die WLAN-Seite? Erlaubt ist nur, was nachweislich über das Heimnetz kam (Adressen als a<<24|b<<16|c<<8|d).
// sta: eigene Adresse dort, 0 = nicht verbunden.
inline bool ausHeimnetz(uint32_t lokal, uint32_t gegenstelle, uint32_t sta) {
  const uint32_t AP = 0xC0A80400, M = 0xFFFFFF00;   // 192.168.4.0/24
  return sta && gegenstelle && lokal == sta && ((gegenstelle & M) != AP || (sta & M) == AP);
}
// Netznamen dürfen beliebige Bytes enthalten
inline std::string json(const char *s) {
  std::string o = "\"";
  for (; *s; s++) {
    unsigned char c = *s;
    if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
    else if (c < 0x20) { const char *h = "0123456789abcdef"; o += "\\u00"; o += h[c >> 4]; o += h[c & 15]; }
    else o += (char)c;
  }
  return o + "\"";
}
}  // namespace wlanl
