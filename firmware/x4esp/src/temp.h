// DS18B20 an IO20 (J4/J5 parallel, je 1 3V3 · 2 DQ · 3 GND; Pull-up auf der Platine). Eigener Task auf Kern 0:
// 1-Wire sperrt kurz die Interrupts des eigenen Kerns, der Bus (Antwortfenster) läuft auf Kern 1.
// Alle 10 s messen (12 Bit, 750 ms Wandlung). Zuordnung Vorlauf/Rücklauf über die ROM-Adresse (J4/J5 sind
// parallel und nicht unterscheidbar), dauerhaft gespeichert: /set?vorlauf=<rom>&ruecklauf=<rom>.
#pragma once
#include <Arduino.h>

namespace temp {
constexpr int MAX = 4;
struct Sensor {
  char rom[17];        // 16 Hex-Zeichen
  float c;             // °C, NAN = Lesefehler
  uint32_t errors;     // Lesefehler seit dem Start (CRC, 85 °C-Startwert, -127)
  const char *role;    // "vorlauf", "ruecklauf" oder ""
};
void init();
int list(Sensor *out);                       // gefundene Fühler, Anzahl
bool assign(const char *role, const String &rom);   // role = "vorlauf"/"ruecklauf"; rom leer = Zuordnung löschen
bool value(const char *role, float *c);      // Temperatur der Rolle, false ohne gültigen Wert
}  // namespace temp
