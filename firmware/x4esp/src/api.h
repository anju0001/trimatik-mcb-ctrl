// Lese-API für andere Programme (Home Assistant, Skripte …): GET /api/v1/status. Fertig umgerechnete Werte, null = unbekannt.
// Felder werden in v1 nur ergänzt, nie umbenannt oder entfernt (README). /status.json dagegen gehört der Webseite und darf sich ändern.
#pragma once
#include <Arduino.h>

namespace api {
String status();   // nimmt selbst control::Guard
}  // namespace api
