// Lese-API für andere Programme (Home Assistant, Skripte …): GET /api/v1/status. Fertig umgerechnete Werte, null = unbekannt.
// Felder werden in v1 nur ergänzt, nie umbenannt oder entfernt (README). /status.json dagegen gehört der Webseite und darf sich ändern.
#pragma once
#include <Arduino.h>

namespace api {
String status();   // nimmt selbst control::Guard
uint32_t kurz();   // ändert sich, wenn Betriebsart, Brenner, Pumpen, Zeitprogramm, Störung oder Bus wechseln (MQTT sendet dann sofort); ohne Mischer, der dauernd läuft
}  // namespace api
