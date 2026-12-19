// Temperaturverlauf und Brennerlaufzeit: 24 h (2-min-Mittel) und 7 Tage (15-min-Mittel) im RAM, dazu ein Archiv im Flash (2-min-Mittel,
// ≈ 5 bis 10 Monate), aus dem der RAM nach einem Neustart oder Update wieder gefüllt wird, sobald die Uhrzeit bekannt ist.
// Flash-Zugriffe halten beide Kerne an (Antwortfenster zur CPU ≈ 1 ms): Geschrieben werden nur 16 Byte alle 2 min in einer Buspause, gelöscht
// wird nur auf Vorrat, solange der ESP nicht steuert. Gelesen wird über den Cache (mmap), das hält nichts an.
#pragma once
#include <Arduino.h>

namespace hist {
void init();
void tick();                 // aus der Hauptschleife
String json(bool week);      // false = 24 h, true = 7 Tage
// Archiv für den Export: Sektoren zu 4096 Byte, 0 = ältester. nullptr = gibt es nicht. Aufbau einer Zeile: hist.cpp, packe()
uint32_t sektoren();
const uint8_t *sektor(uint32_t i);
}  // namespace hist
