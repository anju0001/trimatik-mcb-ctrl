// Rückfall nach einem Update: Eine neu geflashte Version gilt erst, wenn sie 3 min läuft und danach über das WLAN (nicht das Einrichtungs-WLAN)
// eine Anfrage an die Webseite beantwortet hat. Sonst startet nach 12 min, oder bei einem Absturz bzw. Stromausfall davor, wieder die alte.
// Bis dahin bleibt der Bypass: Die Freigabe schreibt in den Flash und hält dabei beide Kerne an.
#pragma once
#include <stdint.h>

namespace freigabe {
void init();      // ganz am Anfang von setup(): eigener Task, unabhängig vom WLAN
void anfrage();   // aus dem Web-Task, nach der Antwort
void neustart();    // startet neu, notfalls erzwungen nach 10 s (hängendes WLAN)
uint32_t restS();  // Rest der Probezeit, 0 = keine
bool offen();     // noch nicht freigegeben: kein weiteres Update annehmen, es überschriebe die alte Version
}  // namespace freigabe
