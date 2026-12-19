// WLAN: gespeicherte Netze (NVS), Wechsel mit Probe und Rückkehr, Einrichtungs-WLAN.
// - Ein neues Netz wird erst gespeichert, wenn die Verbindung steht und binnen 10 min jemand die Webseite darüber öffnet. Sonst geht es zurück
//   ins bisherige: Ein Netz, in dem keiner das Board erreicht (Gastnetz), sperrt so niemanden aus.
// - Einrichtungs-WLAN (offen, sonst käme im Notfall niemand hinein): ohne gespeichertes Netz sofort, sonst nach 3 min ohne Verbindung oder 10 min auf Knopfdruck.
//   Darüber ist nur die WLAN-Seite erreichbar (net.cpp), nicht die Bedienung der Heizung.
// tick() läuft im OTA-Task auf Kern 0, die Befehle kommen aus dem Web-Task.
#pragma once
#include <Arduino.h>

namespace wlan {
void init();
void tick();
bool verbunden();
bool apOffen();
void bestaetige();                       // Anfrage kam über das WLAN an
void apBenutzt();                        // jemand bedient die Einrichtungsseite: so lange keine anderen Netze probieren
String json();                           // ohne Passwörter
// Befehle; Rückgabe "" = angenommen, sonst Fehlertext
String verbinde(const String &ssid, const String &pw, bool gespeichert);   // gespeichert: Passwort aus der Liste
String loesche(const String &ssid);
void suche();
void apOeffnen();
}  // namespace wlan
