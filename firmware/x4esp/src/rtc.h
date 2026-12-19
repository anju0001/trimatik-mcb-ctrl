// Batteriegepufferte Uhr DS3231 am Touch-I2C (J3: 1 3V3, 2 GND, 11 SDA IO43, 12 SCL IO0), Adresse 0x68. Wird selbst erkannt, auch
// später im Betrieb; ohne RTC ändert sich nichts. Eigener Task auf Kern 0, I2C mit Zeitlimit. Gespeichert wird UTC.
#pragma once
#include <stdint.h>

namespace rtc {
enum class State : uint8_t { None, Invalid, Ok };   // nicht gefunden | gefunden, Zeit ungültig (Batterie war leer/neu) | ok
enum class Batterie : uint8_t { Ungeprueft, Gehalten, Leer };   // nur nach einem Einschalten feststellbar, die Spannung misst der Chip nicht
struct Info {
  int64_t zeit;          // Uhrzeit des Chips (UTC), 0 = nicht lesbar
  bool gemessen;         // Abweichung bekannt?
  int32_t abweichungMs;  // beim letzten Nachstellen, > 0: ging vor
  int64_t gemessenT;
  Batterie batterie;
  int64_t batterieT;     // wann festgestellt, 0 = unbekannt
};
void init();
Info info();
State state();
void timeSynced();   // Systemzeit kommt gerade frisch von NTP (später: von Hand) -> RTC nachstellen
}  // namespace rtc
