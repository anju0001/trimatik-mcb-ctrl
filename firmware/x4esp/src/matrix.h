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

// Diagnose (nur RAM): warum Bursts verworfen werden. "erst" = erster Burst eines Zyklus, "wdh" = Wiederholung nach 66 ms.
struct Diag {
  uint32_t isr[4];          // Zeilenflanken (ISR) je Zeile, Index wie im Burst: 16, 22, 11, 17
  uint32_t missed[4];       // Zeile beim Abtasten schon wieder LOW
  uint32_t changed[4];      // Zeile während des Lesens gewechselt
  uint32_t late[4];         // Abtastung > 1 ms nach der Flanke
  uint32_t incomplete[2];   // X4-17 erreicht, aber nicht alle 4 Zeilen gesehen oder Burst > 8 ms   [erst, wdh]
  uint32_t mismatch[2];     // Burst komplett, aber ungleich dem vorigen                          [erst, wdh]
  uint32_t ok[2];           // Burst komplett und gleich dem vorigen (übernommen)                 [erst, wdh]
  uint32_t complete[2];     // Burst komplett (gleich oder ungleich)                              [erst, wdh]
  uint32_t wakeMaxUs;       // längste Zeit Flanke -> Task wach
  uint32_t wakeLate;        // Task erst > 600 µs nach der Flanke wach
  uint32_t r16GapMaxMs;     // längster Abstand zweier X4-16-Flanken (CPU-Abfrage selbst)
  uint32_t pubGapMaxMs;     // längster Abstand zweier übernommener Bursts
  uint32_t gaps;            // Lücken > 3 s ohne übernommenen Burst
  uint8_t lastMisRaw[4], lastMisPrev[4];   // letzte Ungleichheit: neuer und voriger Burst
  uint8_t lastIncSeen;      // letzte Unvollständigkeit: gesehene Zeilen (Bitmaske)
  uint32_t lastIncUs;       // ... und Burstdauer bis X4-17
};

void init();                 // startet den Abtast-Task (Kern 1)
Diag diag();
// Flankenaufzeichnung (Diagnose): letzte 256 Ereignisse als Text; frozen = Kopie beim Beginn der letzten Lücke > 3 s
String trace(bool frozen);
Panel get();
uint32_t msSinceRowEdge();   // Zeit seit der letzten Zeilenflanke (Relais nur kurz nach einem Burst schalten)
uint32_t heartbeat();
}  // namespace matrix
