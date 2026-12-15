// Panel-Matrix mitlesen: Zeilen X4-16/22/11/17 (aktiv HIGH, je 1,04 ms, Burst alle 1,70 s + Wiederholung nach 66 ms),
// Spalten auf der Platinenseite (J2). Liest im Bypass dasselbe wie die CPU, im ESP-Betrieb nur noch das echte Panel.
#pragma once
#include <Arduino.h>

namespace matrix {
struct Panel {
  uint8_t s[6];       // Codes S1..S6 (0..15), Kodierung siehe esp32_x3_schaltplan.md
  uint8_t pumps;      // Bit 1 = Pumpenschalter HK A auf Abschalt, Bit 2 = HK B
  uint32_t bursts;    // Anzahl gültiger, bestätigter Bursts
  uint32_t tMs;       // millis() des letzten bestätigten Bursts
  bool valid;
};

void init();                 // startet den Abtast-Task (Kern 1)
Panel get();
uint32_t msSinceRowEdge();   // Zeit seit der letzten Zeilenflanke (Relais nur kurz nach einem Burst schalten)
uint32_t heartbeat();
}  // namespace matrix
