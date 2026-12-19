// Beobachtete Kanäle der Schaltuhr, je Wochentag in Schritten von 5 min: gesehen? ein? Teilwissen bleibt erhalten und wächst zusammen.
// Abgetastet wird in der Mitte eines Schritts, Schaltzeiten runden also auf 5 min (Gangfehler der Uhr bis 2 min verschwinden).
// Ohne Arduino-Abhängigkeit, Test: test_host/test.cpp
#pragma once
#include <stdint.h>
#include "zeitplan.h"

namespace lern {
constexpr int SCHRITT = 5, SLOTS = 1440 / SCHRITT;
struct Tag { uint8_t gesehen[SLOTS / 8], an[prog::CHANNELS][SLOTS / 8]; };
struct Fenster { int16_t an, ab; };   // Minuten, -1 = Schaltpunkt noch nicht gesehen

inline bool hat(const uint8_t *p, int i) { return p[i / 8] >> i % 8 & 1; }
inline void setBit(uint8_t *p, int i, bool v) { p[i / 8] = (uint8_t)((p[i / 8] & ~(1 << i % 8)) | v << i % 8); }

// true = anders als beim letzten Mal (Vorwoche); das Neue gilt
inline bool setze(Tag &t, int slot, uint8_t kanalbyte) {
  bool alt = hat(t.gesehen, slot), anders = false;
  for (int c = 0; c < prog::CHANNELS; c++) {
    bool v = kanalbyte & prog::CH_BITS[c];
    if (alt && hat(t.an[c], slot) != v) anders = true;
    setBit(t.an[c], slot, v);
  }
  setBit(t.gesehen, slot, true);
  return anders;
}
inline int anzahl(const Tag &t) {
  int n = 0;
  for (int i = 0; i < SLOTS; i++) n += hat(t.gesehen, i);
  return n;
}
// Zeiträume eines Kanals; Rückgabe = Anzahl (kann größer als max sein). Ungesehenes zwischen zwei „ein“ trennt nicht.
inline int fenster(const Tag &t, int c, Fenster *out, int max) {
  int n = 0;
  bool offen = false;
  Fenster f = {};
  int letzter = -1;   // letzter gesehener Schritt
  for (int i = 0; i < SLOTS; i++) {
    if (!hat(t.gesehen, i)) continue;
    bool v = hat(t.an[c], i), direkt = letzter == i - 1;   // auch am Tagesanfang: 0:00
    if (v && !offen) f.an = direkt ? i * SCHRITT : -1;
    if (!v && offen) {
      f.ab = direkt ? i * SCHRITT : -1;
      if (n < max) out[n] = f;
      n++;
    }
    offen = v;
    letzter = i;
  }
  if (offen) {
    f.ab = letzter == SLOTS - 1 ? 1440 : -1;
    if (n < max) out[n] = f;
    n++;
  }
  return n;
}
}  // namespace lern
