// Update über die Webseite: signierte Datei (.x4fw) in Stücken in den PSRAM, prüfen, erst auf ausdrücklichen Befehl in die andere Partition
// schreiben und neu starten. Danach gilt die Probezeit (freigabe.h). Bis zum Installieren läuft die Steuerung unverändert weiter.
// Alles außer dem Installieren läuft im Web-Task; wer aufruft, hat den Expertenmodus geprüft.
#pragma once
#include <Arduino.h>

namespace update {
void init();                // meldet das Ergebnis des letzten Updates
void tick();                // aus dem OTA-Task: Ergebnis melden
// Ein Stück der Datei ab 'offset': ablegen, dann übernehmen (erst, wenn es ganz da ist). Das erste ist genau der Kopf (256 Byte).
bool lege(uint32_t offset, uint32_t pos, const uint8_t *d, size_t n);
String uebernimm(uint32_t offset, uint32_t n);   // "" = ok
String installiere();
void verwerfe();
bool laeuft();              // schreibt gerade in den Flash
String json();
}  // namespace update
