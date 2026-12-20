// MQTT für Home Assistant: sendet die Werte der Lese-API (api.h) an einen Broker im Heimnetz, mit automatischer Erkennung.
// - Nur senden: Es gibt kein Abonnement, Empfangenes wird ungelesen verworfen. Über MQTT lässt sich die Heizung nicht verstellen.
// - In jeder Betriebsart, auch wenn der ESP steuert. Nur während eines Updates meldet er sich ab.
// - Unverschlüsselt (für TLS fehlt der Speicher), darum nur zu privaten Adressen.
// Eigener Task auf Kern 0 mit niedriger Priorität: Ein langsamer oder fehlender Broker hält nur ihn auf. Schreibt nur beim Speichern in den Flash.
#pragma once
#include <Arduino.h>

namespace mqtt {
struct Wahl {          // gespeicherte Einstellungen
  bool an;
  uint16_t port;
  char host[65], name[65], pw[65];
};
void init();
String json();         // ohne Passwort
// neuesPw: Passwort übernehmen, sonst bleibt das gespeicherte (nur beim selben Broker). Rückgabe "" = ok
String speichere(bool an, const String &host, long port, const String &name, const String &pw, bool neuesPw);
}  // namespace mqtt
