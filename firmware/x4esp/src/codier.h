// Codierung der Regelung (4 Byte, BUSPROTOKOLL.md) mitlesen, anzeigen, sichern und im Expertenmodus ändern.
// Die CPU sendet sie nur beim Einschalten (1F 64..67); nach der Codierebene liest sie sie von der Uhr zurück (0F 64..67).
// Darum bleibt der letzte Stand über Neustarts des ESP gespeichert. Die erste vollständige Codierung wird gesichert.
//
// Schreiben (nur ESP aktiv, nur mit Token aus dem Passwort): 0F 7F -> 84, bis die CPU mehrfach mit 5F 7F 80 quittiert; dann wieder
// 80, die CPU liest 0F 67..64 je zweimal -> neue Werte. Danach bekommt die Schaltuhr dieselben Werte (1F 6x wie beim Einschalten),
// sonst schriebe ihre alte Kopie sie beim nächsten Öffnen der Codierebene zurück. Endgültig bestätigt ist die Änderung, wenn die
// CPU beim nächsten Einschalten dieselben Bytes sendet. Abbruch vor dem Rücklesen: Die CPU bekommt die alten Werte.
#pragma once
#include <Arduino.h>

namespace codier {
void init();
void tick();          // aus der Hauptschleife
bool backup();        // aktuellen Stand sichern; false, solange er unvollständig ist
void vergessen();     // Stand und Sicherung löschen (Umzug an eine andere Regelung); bis zum Neustart wird nichts neu übernommen
String json();
bool aktuell(uint8_t out[4]);   // Bytes 64..67; false, solange unvollständig (unter control::Guard)

// Expertenmodus. Rückgabe "" = ok, sonst Fehlertext
String setPassword(const String &neu, const String &alt);
String login(const String &pw, String *token);
void logout();
bool freigabe(const String &token);       // Token gültig? Verlängert die Freigabe (S4-Diagnose)
String write(const String &token, const String &hex8);   // Bytes 64 65 66 67

// Bus-Tasks (kurz, keine Sperre außer Spinlock)
bool answer(uint8_t addr, uint8_t *v);      // Antwort an die CPU während eines Schreibvorgangs
void nichtGesendet(uint8_t addr);       // die Antwort aus answer() blieb aus (zu spät): zählt nicht als gelesen
bool uhrOverride(uint8_t addr, uint8_t *v); // die Uhr antwortet noch mit ihrer alten Kopie
bool busy();
void onAck();                               // 5F 7F 80 der CPU
}  // namespace codier
