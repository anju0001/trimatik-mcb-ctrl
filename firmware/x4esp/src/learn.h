// Lernt die Programme der Schaltuhr aus ihrem Kanalbyte (0F 45, ≈ alle 1,7 s), in jedem Steuerungslevel.
// Die Uhr überträgt ihre Programme nie; es zählt nur, wann sie Kanäle schaltet. Gesammelt wird je Wochentag in Schritten von 5 min
// (lernlogik.h), auch über Neustarts und Wochen hinweg. Lücken bis 1 h gelten als gesehen, wenn die Uhr davor und danach gleich stand.
// Ein Tag ist gelernt, wenn er ganz gesehen ist. Mehr als 4 Zeiträume = unklar (Handbedienung?). Das zuletzt Gesehene gilt.
// Solange die Schaltuhr gilt, folgen ihr die ESP-Programme: Jeder fertig gelernte Tag wird übernommen. Eine Änderung von Hand beendet das.
#pragma once
#include <Arduino.h>
#include "lernlogik.h"
#include "prog.h"

namespace learn {
struct DayStatus {
  bool known;          // ganz gesehen
  bool unclear;        // mehr als 4 Zeiträume bei einem Kanal
  bool differs;        // die letzte Beobachtung wich von der Vorwoche ab
  uint8_t confirmed;   // so oft ganz und gleich beobachtet
  uint8_t percent;     // gesehener Anteil des Tages
};
void init();
void tick();                          // aus der Hauptschleife
bool complete();                      // alle 7 Tage bekannt und keiner unklar
DayStatus day(int d);                 // 0 = Montag
int windows(int ch, int d, lern::Fenster *out, int max);   // bisher Gesehenes, auch unvollständig
prog::Program learned(int ch);        // nur gelernte Tage
bool adopt();                         // wieder folgen und Gelerntes übernehmen; steuert der ESP, nur vollständig (sonst false)
bool follows();
void ownPrograms();                   // ESP-Programm von Hand geändert: nicht mehr überschreiben
void reset();
}  // namespace learn
