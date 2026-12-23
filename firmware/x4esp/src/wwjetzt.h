// "Warmwasser jetzt aufheizen": Ablauf ohne Arduino-Abhängigkeit, Test: test_host/. Solange er läuft, sieht die Regelung S4 = nur Warmwasser,
// Kanal WW ein und HK A/B aus (Zirkulation bleibt). Alles nur im RAM: Danach und nach einem Neustart gelten wieder die eingestellten Werte.
#pragma once
#include <stdint.h>

namespace wwjetzt {
constexpr uint8_t S4_NUR_WW = 5, KANAL_WW = 0x44, KANAL_HK = 0x33;
constexpr uint32_t ANSTOSS_MS = 120000, START_MS = 600000, FERTIG_MS = 60000, MAX_MS = 7200000;
enum class Ende : uint8_t { Nein, Erreicht, Fertig, StartetNicht, Zeit };

inline uint8_t kanal(uint8_t k) { return (k & ~KANAL_HK) | KANAL_WW; }

struct Lauf {
  bool an = false, geladen = false, anstoss = false;
  uint32_t t0 = 0, tLaden = 0;

  void start(uint32_t now) {
    an = anstoss = true;
    geladen = false;
    t0 = tLaden = now;
  }
  // Knapp unter dem Sollwert beginnt die Regelung wegen ihrer Schalthysterese (nicht dokumentiert) von selbst nicht. Bis sie lädt, höchstens
  // 2 min, bekommt sie S3 um 3 Rasten (6 K) höher gezeigt; das Ziel bleibt S3.
  uint8_t s3(uint8_t code) const { return an && anstoss && code ? (code > 12 ? 15 : code + 3) : code; }

  // ist2/soll2 = Speicher und Ziel in halben °C, -1 = unbekannt; laedt = rote Lampe oder Speicherladepumpe
  Ende schritt(uint32_t now, int ist2, int soll2, bool laedt) {
    if (!an) return Ende::Nein;
    Ende e = Ende::Nein;
    if (laedt) {
      geladen = true;
      tLaden = now;
    }
    if (geladen || now - t0 >= ANSTOSS_MS) anstoss = false;
    if (ist2 >= 0 && soll2 >= 0 && ist2 >= soll2) e = Ende::Erreicht;
    else if (geladen && now - tLaden >= FERTIG_MS) e = Ende::Fertig;
    else if (!geladen && now - t0 >= START_MS) e = Ende::StartetNicht;
    else if (now - t0 >= MAX_MS) e = Ende::Zeit;
    if (e != Ende::Nein) an = false;
    return e;
  }
};
}  // namespace wwjetzt
