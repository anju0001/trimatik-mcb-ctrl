// Lernt die Programme der Schaltuhr aus ihrem Kanalbyte (0F 45, ≈ alle 1,7 s), in jedem Steuerungslevel.
// Die Uhr überträgt ihre Programme nie; es zählt nur, wann sie Kanäle schaltet. Ein Wochentag gilt erst nach
// lückenloser Beobachtung von 0:00 bis 24:00 (gültige NTP-Zeit). Mehr als 4 Zeiträume = unklar (Handbedienung?).
// Übernehmen in die ESP-Programme nur auf Anforderung (Web/Display).
#pragma once
#include <Arduino.h>
#include "prog.h"

namespace learn {
struct DayStatus {
  bool known;          // mindestens einmal vollständig beobachtet
  bool unclear;        // mehr als 4 Zeiträume bei einem Kanal
  bool differs;        // letzte Beobachtung wich von der vorigen ab
  uint8_t confirmed;   // so oft gleich beobachtet
};
void init();
void tick();                          // aus der Hauptschleife
bool complete();                      // alle 7 Tage bekannt und keiner unklar
DayStatus day(int d);                 // 0 = Montag
prog::Program learned(int ch);
bool adopt();                         // gelernte Programme in die ESP-Programme übernehmen
void reset();
}  // namespace learn
