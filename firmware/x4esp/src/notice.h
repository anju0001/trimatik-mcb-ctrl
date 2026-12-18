// Meldungen an die Bedienung (Display: "!" in einer Ecke, Antippen zeigt das Popup; Web-UI: Liste).
// Hinweis = Bedienung am Panel/an der Uhr ignoriert u. Ä.; Fehler = Rückfall in den Bypass, Sperre, Störung.
#pragma once
#include <Arduino.h>

namespace notice {
enum Level : uint8_t { HINWEIS = 0, FEHLER = 1 };
struct Entry {
  uint32_t id;
  uint32_t ms;          // millis() beim Eintrag
  char when[24];        // "Mo 14.12. 14:05" (falls Uhrzeit gültig)
  uint16_t count;       // so oft seit dem letzten Quittieren
  Level level;
  bool acked;
  char text[160];
};
void add(Level lvl, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
int list(Entry *out, int max);   // neueste zuerst
int unacked();                   // für das "!" (0 = kein Symbol)
bool unackedError();             // "!" rot statt neutral
void ack(uint32_t id);           // 0 = alle
void remove(uint32_t id);        // löscht nur quittierte, 0 = alle quittierten
}  // namespace notice
