// Temperaturverlauf und Brennerlaufzeit im RAM: 24 h (2-min-Mittel) und 7 Tage (15-min-Mittel).
// Bewusst nicht im Flash: Schreiben/Löschen hält beide Kerne an und gefährdet das Antwortfenster zur CPU (≈ 1 ms).
// Nach einem Neustart des ESP beginnt der Verlauf neu.
#pragma once
#include <Arduino.h>

namespace hist {
void tick();                 // aus der Hauptschleife
String json(bool week);      // false = 24 h, true = 7 Tage
}  // namespace hist
