#include "texts.h"

namespace texts {
static const char *NAMES[6] = {"Raumtemperatur normal (S1)", "Raumtemperatur reduziert (S2)", "Warmwasser (S3)",
                               "Programmwahl (S4)", "Neigung (S5)", "Niveau (S6)"};
static const char *PROG[6] = {"Dauernd Abschalt", "Normal/Absenk", "Normal/reduziert", "Dauernd Normal",
                              "Dauernd reduziert", "nur Warmwasser"};
static const char *NEIGUNG[16] = {"0,2", "0,4", "0,6", "0,7", "0,8", "0,9", "1,0", "1,1",
                                  "1,2", "1,4", "1,6", "1,8", "2,0", "2,2", "2,4", "2,6"};

const char *switchName(int idx) { return (idx >= 0 && idx < 6) ? NAMES[idx] : "?"; }

static String signedK(int v) { return v == 0 ? String("N") : (v > 0 ? "+" : "") + String(v) + " K"; }

String switchValue(int idx, uint8_t c) {
  c &= 0x0F;
  switch (idx) {
    case 0: return signedK((int)c - 7);
    case 1: return signedK((int)c - 9);
    case 2: return c == 0 ? String("aus") : String(30 + 2 * c) + " °C";   // Codierung 23 kann die Skala verschieben
    case 3: return c < 6 ? String(PROG[c]) : "Diagnose " + String(c - 5);
    case 4: return NEIGUNG[c];
    case 5: return String((int)c * 3 - 12);
  }
  return "?";
}

String kanalText(uint8_t k) {
  String s;
  s += "HK A "; s += (k & 0x11) ? "ein" : "aus";
  s += ", HK B "; s += (k & 0x22) ? "ein" : "aus";
  s += ", WW "; s += (k & 0x44) ? "ein" : "aus";
  s += ", Zirk. "; s += (k & 0x88) ? "ein" : "aus";
  return s;
}

String pumpsText(uint8_t p) {
  String s = "Pumpe HK A ";
  s += (p & 0x02) ? "Abschalt" : "Automatik";
  s += ", HK B ";
  s += (p & 0x04) ? "Abschalt" : "Automatik";
  return s;
}
}  // namespace texts
