// Blinken der Panel-LEDs erkennen. Ohne Arduino-Abhängigkeit, Test: test_host/.
// Gemessen (Dummy, 18.12.2026): grün wechselt alle 1,70 s, einmal je CPU-Zyklus. Rot blinkt meist im Gegentakt mit, kann aber
// auch dunkel bleiben (S4-Diagnose 4) -> nur grün zählt. Blinken = 5 Wechsel im Abstand von 1,2–2,3 s, Ende nach 4 s ohne.
// Ein Pegel gilt erst nach 60 ms: Störspitzen und schnelles Schalten sind kein Blinken.
#pragma once
#include <stdint.h>

struct BlinkDetector {
  static constexpr uint32_t STABLE_MS = 60, MIN_MS = 1200, MAX_MS = 2300, END_MS = 4000;
  struct Line {
    bool level = false, raw = false;
    uint32_t tRaw = 0;
    bool feed(bool v, uint32_t now) {   // true = entprellter Wechsel
      if (v != raw) {
        raw = v;
        tRaw = now;
      }
      if (raw == level || now - tRaw < STABLE_MS) return false;
      level = raw;
      return true;
    }
  } green, red;
  uint32_t tGreen = 0, tRed = 0, toggles = 0;
  bool redSeen = false, on = false, redOn = false;

  bool feed(bool g, bool r, uint32_t now) {   // true = LED-Wechsel (fürs Log)
    bool cg = green.feed(g, now), cr = red.feed(r, now);
    if (cg) {
      uint32_t d = now - tGreen;
      toggles = (toggles && d >= MIN_MS && d <= MAX_MS) ? toggles + 1 : 1;
      tGreen = now;
    }
    if (cr) {
      tRed = now;
      redSeen = true;
    }
    if (toggles && now - tGreen > END_MS) toggles = 0;
    if (redSeen && now - tRed > END_MS) redSeen = false;
    on = toggles >= 5;
    redOn = on && redSeen;
    return cg || cr;
  }
};
