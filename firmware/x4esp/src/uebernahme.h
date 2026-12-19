// Umschalten auf „ESP steuert die Einstellwerte“: Der ESP beginnt mit dem, was gerade am Panel eingestellt ist (und die Seite beim
// Mitlesen zeigt), nicht mit alten gespeicherten Sollwerten. Reine Logik, Test: test_host/test.cpp
#pragma once
#include <stdint.h>

namespace uebernahme {
constexpr int32_t FRISCH_MS = 10000;   // das Panel wird alle ≈ 2 s gelesen
// false = Panel nicht lesbar oder in einer Diagnosestellung: Die gespeicherten Werte bleiben
inline bool vomPanel(bool gueltig, uint32_t tMs, uint32_t jetzt, const uint8_t panel[6], uint8_t pumpen, uint8_t s[6], uint8_t *p) {
  if (!gueltig || (int32_t)(jetzt - tMs) > FRISCH_MS || panel[3] > 5) return false;
  for (int i = 0; i < 6; i++) s[i] = panel[i] & 0x0F;
  *p = pumpen & 0x06;
  return true;
}
}  // namespace uebernahme
