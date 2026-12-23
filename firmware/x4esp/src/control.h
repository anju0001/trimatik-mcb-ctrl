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

// Sperre zwischen Hauptschleife und Web-Task: Wer Zustand ändert oder zusammenhängend liest, hält sie – aber nie
// während einer Netzwerkausgabe (ein langsamer Client dürfte sonst den Watchdog-Kick der Relais aufhalten).
struct Guard {
  Guard();
  ~Guard();
};

void init();
void loop();                       // aus der Arduino-Hauptschleife, ≈ alle 10 ms

Mode mode();
String lastFault();

// Einstellungen (Preferences, bleiben über Neustarts)
void setLevel(Level l);            // übernimmt die Schalter das erste Mal: Sollwerte = Stellungen am Panel (uebernahme.h)
Level level();
bool espSwitches();                // ESP bestimmt die Schalter (Voll, Schalter)
bool espKanaele();                 // ESP bestimmt die Kanäle (Voll, Kanaele)
void setRelayHold(uint8_t pct);
void unlock();                     // Sperre nach Fehler-Resets/Fehlern aufheben
void forceBypass(const char *why); // z. B. OTA
enum Halter : uint8_t { PROBEZEIT = 1, OTA = 2, UPDATE = 4 };
void holdBypass(Halter wer, bool on);   // keine neue Übernahme, solange einer hält; jeder hebt nur seine eigene Sperre auf
struct Health { uint32_t resetReason, badResets, stalls, kickGapMaxMs, guardMaxUs; };
void guardGewartet(uint32_t us);   // Hauptschleife: so lange stand sie vor der Sperre
Health health();
#ifdef TEST_HAENGER
void testBlock(uint32_t ms);       // nur Testvariante: Hauptschleife einmal so lange anhalten
#endif

// Sollwerte des ESP (gelten nur, wenn der jeweilige Teil vom ESP gesteuert wird; sonst false)
// Schalter: idx 0..5 = S1..S6, code 0..15 (dauerhaft gespeichert); Pumpen: Bit 1 = HK A Abschalt, Bit 2 = HK B
bool setSwitch(uint8_t idx, uint8_t code);
// S4 ab Code 6 = Diagnose (schaltet Relais direkt): nur aus dem Expertenmodus, nie dauerhaft gespeichert. endDiagnose() stellt die
// Stellung davor wieder her (Ende des Expertenmodus); nach einem Neustart gilt sie ohnehin
bool diagnoseAktiv();
void endDiagnose();
bool setPumps(uint8_t bits);
// Kanäle von Hand: mask aus 0x11/0x22/0x44/0x88, value = Bits innerhalb mask; gilt bis zum nächsten Schaltpunkt
bool setKanal(uint8_t mask, uint8_t value);
void clearKanal();
// Warmwasser jetzt aufheizen (wwjetzt.h): überstimmt vorübergehend Programmwahl und Kanäle in jedem Level außer Aus, Ziel ist S3
bool wwStart(String *why);
void wwStop(const char *why);      // ohne Wirkung, wenn nichts läuft

struct Effective {
  uint8_t s[6];       // was die CPU sieht (im Bypass: Panel)
  uint8_t pumps;
  uint8_t kanal;      // was die CPU auf 0F 45 bekommt (im Bypass: Schaltuhr)
  uint8_t espS[6];    // Sollwerte des ESP für die Schalter (Grundwerte)
  uint8_t zeitS[6];   // jetzt abweichender Code nach Wochenplan, sonst prog::KEIN_WERT; geht vor espS
  uint8_t espPumps;
  uint8_t ovKanalMask;   // Kanäle mit Handvorgabe
  uint8_t ovKanalWert;   // ihre Werte (kanal kann wegen wwJetzt davon abweichen)
  bool wwJetzt;          // Warmwasser wird auf Knopfdruck aufgeheizt
  uint8_t wwCode;        // Ziel dafür: Stellung von S3, 0 = aus
  bool kanalFromProg;    // Kanäle aus ESP-Programm (false: Schaltuhr, auch als Rückfall ohne Uhrzeit)
};
Effective effective();

// vom Bus-Task (CPU-Seite) aufgerufen: Antwort auf 0F 45
bool kanalAnswer(uint8_t *out);

bool stoerungBlinkt();   // grün blinkt
bool rotBlinkt();        // dabei blinkt auch rot (Gegentakt)
}  // namespace control
