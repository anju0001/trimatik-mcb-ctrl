// Datenmodell der Zeitprogramme. Ohne Arduino-Abhängigkeit, Test: test_host/.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace prog {
constexpr int CHANNELS = 4;           // 0 HK A (0x11), 1 HK B (0x22), 2 WW (0x44), 3 Zirk. (0x88)
constexpr int WINDOWS = 10;           // Zeiträume je Tag und Kanal im ESP (mehr als die Uhr)
constexpr int CLOCK_WINDOWS = 4;      // Schaltuhr: max. 4 Zeiträume je Tag und Kanal (Lernmodell)
constexpr uint8_t CH_BITS[CHANNELS] = {0x11, 0x22, 0x44, 0x88};

struct Window { uint16_t on, off; };  // Minuten ab 0:00; on == off = unbenutzt
struct Day { Window w[WINDOWS]; };
struct Program { Day day[7]; };       // 0 = Montag … 6 = Sonntag


// Ist der Kanal am Tag d (0 = Montag) zur Minute m eingeschaltet? Ein Zeitraum über Mitternacht (22:00-06:00) beginnt am
// eingestellten Tag und endet am nächsten Morgen.
inline bool activeAt(const Program &p, int d, uint16_t m) {
  for (const Window &w : p.day[d].w)
    if (w.on < w.off ? (m >= w.on && m < w.off) : (w.on > w.off && m >= w.on)) return true;
  for (const Window &w : p.day[(d + 6) % 7].w)
    if (w.on > w.off && m < w.off) return true;
  return false;
}

// Abweichungen: Ein Einstellwert (S1 bis S3) gilt in einem Zeitraum der Woche anders, z. B. samstags 10-14 Uhr Warmwasser 60 °C. Der
// gespeicherte Sollwert bleibt unberührt und gilt danach (und ohne Uhrzeit) wieder.
constexpr int SONDER = 8;
constexpr uint8_t KEIN_WERT = 0xFF;
struct Sonder {
  uint8_t an, schalter, code, tage;   // schalter 0..2 = S1..S3; tage: Bit 0 = Mo … Bit 6 = So, 0 = Eintrag leer
  uint16_t on, off;                   // Minuten; on > off = bis zum nächsten Morgen
};

inline bool sonderGilt(const Sonder &s, int d, uint16_t m) {
  if (!s.an) return false;
  bool heute = s.tage >> d & 1, gestern = s.tage >> ((d + 6) % 7) & 1;
  if (s.on < s.off) return heute && m >= s.on && m < s.off;
  return (heute && m >= s.on) || (gestern && m < s.off);
}

// Je Schalter der jetzt abweichende Code, sonst KEIN_WERT
inline void sonderCodes(const Sonder *l, int d, uint16_t m, uint8_t out[6]) {
  memset(out, KEIN_WERT, 6);
  for (int i = 0; i < SONDER; i++)
    if (l[i].tage && l[i].schalter < 3 && sonderGilt(l[i], d, m)) out[l[i].schalter] = l[i].code & 0x0F;
}

inline bool sonderUeberlappt(const Sonder &a, const Sonder &b) {
  constexpr int WOCHE = 7 * 1440;
  if (!a.an || !b.an || a.schalter != b.schalter) return false;
  int la = (a.off - a.on + 1440) % 1440, lb = (b.off - b.on + 1440) % 1440;
  if (!la) la = 1440;   // 0-24 Uhr
  if (!lb) lb = 1440;
  for (int i = 0; i < 7; i++)
    for (int k = 0; k < 7; k++) {
      if (!(a.tage >> i & 1) || !(b.tage >> k & 1)) continue;
      int ab = ((k * 1440 + b.on) - (i * 1440 + a.on) + WOCHE) % WOCHE;
      if (ab < la || (WOCHE - ab) % WOCHE < lb) return true;
    }
  return false;
}

// Ganze Liste als Text: "an,schalter 1..3,code,tage,hh:mm-hh:mm" je Eintrag, getrennt durch ';', z. B. "1,3,15,6,10:00-14:00"; leer = keine.
// nullptr = gelesen, sonst der Grund (dann bleibt out unverändert)
inline const char *sonderLesen(const char *t, Sonder out[SONDER]) {
  Sonder l[SONDER] = {};
  for (int n = 0; *t; n++) {
    if (n >= SONDER) return "Hoechstens 8 Abweichungen";
    unsigned an, s, c, h1, m1, h2, m2;
    char tage[8];
    int len = 0;
    if (sscanf(t, "%1u,%1u,%2u,%7[1-7],%2u:%2u-%2u:%2u%n", &an, &s, &c, tage, &h1, &m1, &h2, &m2, &len) != 8 || (t[len] && t[len] != ';'))
      return "Abweichung: an,schalter,wert,tage,hh:mm-hh:mm";
    if (an > 1 || s < 1 || s > 3 || c > 15) return "Abweichung: nur S1 bis S3 mit Wert 0 bis 15";
    unsigned on = h1 * 60 + m1, off = h2 * 60 + m2;
    if (m1 > 59 || m2 > 59 || on >= 1440 || off > 1440 || on == off) return "Abweichung: Zeitraum ungueltig";
    l[n] = {(uint8_t)an, (uint8_t)(s - 1), (uint8_t)c, 0, (uint16_t)on, (uint16_t)off};
    for (const char *p = tage; *p; p++) l[n].tage |= 1u << (*p - '1');
    for (int i = 0; i < n; i++)
      if (sonderUeberlappt(l[i], l[n])) return "Zwei Abweichungen fuer denselben Einstellwert ueberschneiden sich";
    t += len;
    if (*t == ';' && !*++t) return "Abweichung: Eintrag fehlt nach ;";
  }
  memcpy(out, l, sizeof(l));
  return nullptr;
}
}  // namespace prog
