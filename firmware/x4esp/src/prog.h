// Zeitprogramme des ESP: Im ESP-Betrieb kommen die Kanäle HK A / HK B / WW / Zirk.
// aus diesen Programmen, das Kanalbyte der Schaltuhr wird ignoriert. Uhrzeit per NTP (WLAN).
// Ohne gültige Uhrzeit (z. B. nach Stromausfall ohne WLAN) dient das Kanalbyte der Schaltuhr als Rückfallebene.
#pragma once
#include <Arduino.h>
#include "zeitplan.h"

namespace prog {
constexpr int64_t TIME_MIN = 1767225600;   // 1.1.2026: frühere Systemzeit = noch nicht gestellt
void init();                          // lädt die Programme (Standard wie Schaltuhr ab Werk: täglich 6–22 Uhr), startet NTP
bool timeValid();
// Kanalbyte nach Programm zur aktuellen Zeit; false ohne gültige Uhrzeit
bool kanal(uint8_t *out);
Program get(int ch);
void set(int ch, const Program &p);   // speichert dauerhaft (ohne Prüfung; Eingaben über setDays)

// Programmmodus:
//   Original  = bildet die Schaltuhr genau ab: max. 4 Zeiträume je Tag und Kanal, Eingabe für EINEN Tag oder die
//               ganze Woche, Zeiträume innerhalb 0–24 Uhr
//   Erweitert = alle Freiheiten: bis zu 10 Zeiträume, beliebige Tagesgruppen (z. B. Mo+Di, Mi+Fr)
enum class Mode : uint8_t { Original = 0, Erweitert = 1 };
Mode mode();
// Wechsel nach Original nur, wenn alle Programme hineinpassen; sonst false und Grund in *why
bool setMode(Mode m, String *why);
// Eingabe: Tage als Bitmaske (Bit 0 = Mo … Bit 6 = So), Zeiträume; prüft gegen den Modus. false + Grund bei Verstoß
bool setDays(int ch, uint8_t dayMask, const Window *w, int n, String *why);
// Abweichende Einstellwerte (zeitplan.h), unabhängig vom Programmmodus. codes: je Schalter der jetzt geltende Code oder KEIN_WERT
void abweichend(uint8_t codes[6]);    // ohne gültige Uhrzeit: keine
bool setSonder(const String &liste, String *why);   // ersetzt die ganze Liste
String sonderJson();                  // Einträge im Format von sonderLesen()
String stampText();                   // "Mo 14.12. 14:05" bzw. "--"
String nowText();                     // "Mo 14:05" bzw. "--"
}  // namespace prog
