// Datenmodell der Zeitprogramme. Ohne Arduino-Abhängigkeit, Test: test_host/.
#pragma once
#include <stdint.h>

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
}  // namespace prog
