// Zeitprogramme des ESP: Im ESP-Betrieb kommen die Kanäle HK A / HK B / WW / Zirk.
// aus diesen Programmen, das Kanalbyte der Schaltuhr wird ignoriert. Uhrzeit per NTP (WLAN).
// Ohne gültige Uhrzeit (z. B. nach Stromausfall ohne WLAN) dient das Kanalbyte der Schaltuhr als Rückfallebene.
#pragma once
#include <Arduino.h>

namespace prog {
constexpr int CHANNELS = 4;           // 0 HK A (0x11), 1 HK B (0x22), 2 WW (0x44), 3 Zirk. (0x88)
constexpr int WINDOWS = 10;           // Zeiträume je Tag und Kanal im ESP (mehr als die Uhr)
constexpr int CLOCK_WINDOWS = 4;      // Schaltuhr: max. 4 Zeiträume je Tag und Kanal (Lernmodell)
constexpr uint8_t CH_BITS[CHANNELS] = {0x11, 0x22, 0x44, 0x88};

struct Window { uint16_t on, off; };  // Minuten ab 0:00; on == off = unbenutzt
struct Day { Window w[WINDOWS]; };
struct Program { Day day[7]; };       // 0 = Montag … 6 = Sonntag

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
String nowText();                     // "Mo 14:05" bzw. "--"
}  // namespace prog
