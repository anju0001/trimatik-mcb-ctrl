// Bus A/B (BUSPROTOKOLL.md): UART1 = CPU-Seite (RX B von der CPU, TX A zur CPU),
// UART2 = Schaltuhr-Seite (RX A von der Uhr, TX B zur Uhr). 1200 Bd 8E1, TX invertiert (Open-Collector-Transistor).
// Im Bypass wird nur mitgelesen (RX1 = B, RX2 = A). Im ESP-Betrieb beantwortet der ESP die Abfragen der CPU sofort
// aus dem Zwischenspeicher und reicht jedes Byte von B an die echte Uhr weiter.
#pragma once
#include <Arduino.h>

namespace bus {
void init();                    // Tasks auf Kern 1 (ohne WLAN)
void setActive(bool on);        // true = ESP antwortet der CPU und reicht an die Uhr weiter (nur bei angezogenen Relais!)
bool active();

// Zwischenspeicher
bool uhrValue(uint8_t addr, uint8_t *v);   // letzte Antwort der echten Uhr auf 0F addr
uint32_t uhrAgeMs(uint8_t addr);           // Alter dieser Antwort (UINT32_MAX = nie)
bool cpuValue(uint8_t elem, uint8_t *v);   // letzte Meldung der CPU 1F/3F elem vv
void setUhr(uint8_t addr, uint8_t v);      // Zwischenspeicher setzen (nach dem Schreiben der Codierung)
void sendUhr(const uint8_t *d, int n);     // Telegramm als CPU an die Uhr; nur in einer langen Buspause
bool cpuNewer(uint8_t addr);               // CPU-Meldung jünger als die Uhr-Antwort derselben Adresse
uint32_t cpuAgeMs(uint8_t elem);           // Alter dieser Meldung (UINT32_MAX = nie)
uint32_t msSinceCpuByte();                 // Buspause auf B (Relais nur in einer Pause schalten)

// Prüfimpuls: ≈ 40 µs Low auf A zur CPU (TX-Invertierung kurz aus). Kommt er an IO48 an, ist K5 angezogen
// (JP1 steckt, Relais ziehen). Die CPU ignoriert ihn (8051-UART verwirft Startbits < halbe Bitzeit).
// Nur in einer Buspause aufrufen (nicht aus dem Bus-Task). 3 Impulse, alle müssen ankommen.
enum class Probe { Ok, Busy, NoEcho };   // Busy = CPU-Abfrage kam dazwischen, sagt nichts über Relais/JP1
Probe probeA();
uint32_t answersSent();
uint32_t heartbeat();

// gap7F: Abstand eigene Antwort auf 0F 7F -> nächstes Byte der CPU (Ende), in ms. Angenommen ≈ 34 + 9 ms,
// ignoriert (Timeout) ≈ 25 + 9 ms -> accepted/ignored zählen (Schwelle 38 ms; am Prototyp bestätigen)
// Antwortzeit (selbst gemessen): Ende Stoppbit der Abfrage (Startflanke an IO16 + 11 Bit) -> Sendebefehl an den UART,
// vorzeichenbehaftet (negativ = Antwort startet noch im Stoppbit, unkritisch: Abfrage auf B, Antwort auf A).
// Nicht über IO48 gemessen: die Relais-PWM erzeugt dort Störflanken (M10). IO48 prüft nur, ob die Antwort auf der
// Leitung erscheint (latNoEdge = keine Flanke binnen 20 ms).
// latOver = Abfragen, deren Antwort später als 600 µs käme und darum ausbleibt (buszeit.h); probeSuspect = Auffälligkeiten
// der CPU (Rahmenfehler, unbekanntes Telegramm) innerhalb 200 ms nach einem Prüfimpuls
struct Stats {
  uint32_t cpuBytes, uhrBytes, cpuErr, uhrErr, answers, forwarded, unanswered, gap7F, accepted, ignored;
  uint32_t latCount;
  int32_t latMinUs, latMaxUs, latAvgUs;
  uint32_t lateDrop, badBytes;   // Antwort verworfen, weil zu spät; Bytes mit Paritäts-/Rahmenfehler
  uint32_t latOver, latNoEdge, probes, probeSuspect;
  uint32_t probeFail[3];   // Prüfimpuls fehlgeschlagen: [keine Ruhe an IO48, CPU-Abfrage begann, kein Echo]
};
Stats stats();
}  // namespace bus
