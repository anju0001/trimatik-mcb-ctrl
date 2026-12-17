// Klartexte für Schalterstellungen und Kanäle (Kodierung: esp32_x3_schaltplan.md, NOTES.md)
#pragma once
#include <Arduino.h>

namespace texts {
const char *switchName(int idx);            // 0..5 = S1..S6
String switchValue(int idx, uint8_t code);  // z. B. "+2 K", "48 °C", "Normal/Abschalt", "1,2"
String kanalText(uint8_t k);                // z. B. "HK A ein, HK B aus, WW ein, Zirk. aus"
String pumpsText(uint8_t p);
}  // namespace texts
