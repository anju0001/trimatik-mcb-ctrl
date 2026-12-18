// Batteriegepufferte Uhr DS3231 am Touch-I2C (J3: 1 3V3, 2 GND, 11 SDA IO43, 12 SCL IO0), Adresse 0x68. Wird selbst erkannt, auch
// später im Betrieb; ohne RTC ändert sich nichts. Eigener Task auf Kern 0, I2C mit Zeitlimit. Gespeichert wird UTC.
#pragma once
#include <stdint.h>

namespace rtc {
enum class State : uint8_t { None, Invalid, Ok };   // nicht gefunden | gefunden, Zeit ungültig (Batterie war leer/neu) | ok
void init();
State state();
void timeSynced();   // Systemzeit kommt gerade frisch von NTP (später: von Hand) -> RTC nachstellen
}  // namespace rtc
