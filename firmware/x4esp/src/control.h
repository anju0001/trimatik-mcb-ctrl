// Betriebsart (Bypass/Übernahme), Steuerungslevel, Sollwerte, Sicherheitsprüfungen.
// Display (Zahnrad-Menü, Schloss, "!") und Web-UI lesen und steuern ausschließlich über diese Schnittstelle.
#pragma once
#include <Arduino.h>

namespace control {
// Zustand der Übernahme
// NoJumper = Relais ziehen nicht (Prüfimpuls an IO48 fehlt): JP1 gezogen oder K5 defekt -> Bypass, Neuversuch je Minute
enum class Mode : uint8_t { Boot, Bypass, Arming, Active, NoJumper, Locked };
const char *modeName(Mode m);

// Steuerungslevel (einstellbar über Web-UI und Display-Einstellungen):
//   Aus      = nur mitlesen, Regelung wie original
//   Voll     = ESP steuert Schalter UND Kanäle/Programme; Panel und Schaltuhr werden ignoriert (-> Hinweis)
//   Kanaele  = ESP ersetzt nur die Schaltuhr (Kanäle aus ESP-Programmen); Schalter kommen vom Panel
//   Schalter = ESP steuert nur die Schalter; Kanäle kommen von der Schaltuhr
enum class Level : uint8_t { Aus = 0, Voll = 1, Kanaele = 2, Schalter = 3 };
const char *levelName(Level l);

void init();
void loop();                       // aus der Arduino-Hauptschleife, ≈ alle 10 ms

Mode mode();
String lastFault();

// Einstellungen (Preferences, bleiben über Neustarts)
void setLevel(Level l);
Level level();
bool espSwitches();                // ESP bestimmt die Schalter (Voll, Schalter)
bool espKanaele();                 // ESP bestimmt die Kanäle (Voll, Kanaele)
void setRelayHold(uint8_t pct);
void unlock();                     // Sperre nach Fehler-Resets/Fehlern aufheben
void forceBypass(const char *why); // z. B. OTA

// Sollwerte des ESP (gelten nur, wenn der jeweilige Teil vom ESP gesteuert wird; sonst false)
// Schalter: idx 0..5 = S1..S6, code 0..15 (dauerhaft gespeichert); Pumpen: Bit 1 = HK A Abschalt, Bit 2 = HK B
bool setSwitch(uint8_t idx, uint8_t code);
bool setPumps(uint8_t bits);
// Kanäle von Hand: mask aus 0x11/0x22/0x44/0x88, value = Bits innerhalb mask; gilt bis zum nächsten Schaltpunkt
bool setKanal(uint8_t mask, uint8_t value);
void clearKanal();

struct Effective {
  uint8_t s[6];       // was die CPU sieht (im Bypass: Panel)
  uint8_t pumps;
  uint8_t kanal;      // was die CPU auf 0F 45 bekommt (im Bypass: Schaltuhr)
  uint8_t espS[6];    // Sollwerte des ESP für die Schalter
  uint8_t espPumps;
  uint8_t ovKanalMask;   // Kanäle mit Handvorgabe
  bool kanalFromProg;    // Kanäle aus ESP-Programm (false: Schaltuhr, auch als Rückfall ohne Uhrzeit)
};
Effective effective();

// vom Bus-Task (CPU-Seite) aufgerufen: Antwort auf 0F 45
bool kanalAnswer(uint8_t *out);

bool stoerungBlinkt();
}  // namespace control
