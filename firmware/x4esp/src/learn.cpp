#include "learn.h"
#include <Preferences.h>
#include <time.h>
#include "bus.h"
#include "control.h"
#include "log.h"
#include "speicher.h"
#include "notice.h"

namespace learn {
struct Store {
  lern::Tag tag[7];
  uint8_t gleich[7], anders[7];   // so oft ganz und gleich gesehen | letzte Beobachtung wich ab
  int64_t letzteT;                // letzter abgetasteter Schritt (Unixzeit seines Anfangs) und Kanalbyte
  uint16_t heuteN;                // heute gesehene Schritte
  uint8_t letztesK, heuteAnders, heuteD;
};
static Store s;
static Preferences prefs;
static bool wasComplete = false, offen = false, eilig = false;   // offen = noch nicht gespeichert, eilig = in der nächsten Buspause
static bool folgt = true;                         // ESP-Programme folgen der Schaltuhr
static bool pruefen = true;                       // Gelerntes mit den ESP-Programmen vergleichen
static uint32_t tSave = 0;
static void abgleich();
static constexpr uint32_t MAX_AGE_MS = 15000;     // so alt darf die Uhrantwort höchstens sein
static constexpr int LUECKE = 3600 / 60 / lern::SCHRITT, SEK = lern::SCHRITT * 60;
static const char *WD[7] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};

static void save() {
  speicher::bytes(prefs, "s2", &s, sizeof(s));
  offen = eilig = false;
  tSave = millis();
}
void init() {
  prefs.begin("learn", false);
  if (prefs.getBytes("s2", &s, sizeof(s)) != sizeof(s)) memset(&s, 0, sizeof(s));
  prefs.remove("s");   // Lernstand bis 1.2.0
  folgt = prefs.getUChar("folgt", 1);
  wasComplete = complete();
}
void reset() {
  memset(&s, 0, sizeof(s));
  save();
  wasComplete = false;
  LOGF("LERNEN zurueckgesetzt");
}

static void merke(int64_t t, uint8_t k) {   // t = Anfang des Schritts
  time_t x = t;
  struct tm lt;
  localtime_r(&x, &lt);
  int d = (lt.tm_wday + 6) % 7, slot = (lt.tm_hour * 60 + lt.tm_min) / lern::SCHRITT;
  if (slot == 0 || d != s.heuteD) s.heuteN = s.heuteAnders = 0;
  s.heuteD = d;
  bool voll = lern::anzahl(s.tag[d]) == lern::SLOTS;
  if (lern::setze(s.tag[d], slot, k)) s.heuteAnders = voll ? 2 : 1;   // 2 = ein fertig gelernter Tag hat sich geändert
  s.heuteN++;
  if (slot < lern::SLOTS - 1) return;
  if (s.heuteN >= lern::SLOTS) s.gleich[d] = s.heuteAnders ? 1 : s.gleich[d] < 255 ? s.gleich[d] + 1 : 255;
  s.anders[d] = s.heuteAnders != 0;
  DayStatus st = day(d);
  LOGF("LERNEN %s %u %% gesehen%s%s", WD[d], st.percent, st.unclear ? ", unklar (mehr als 4 Zeitraeume)" : "", s.heuteAnders ? ", anders als in der Vorwoche" : "");
  if (s.heuteAnders == 2) notice::add(notice::HINWEIS, "Schaltuhr-Programm %s weicht von der Vorwoche ab (geaendert oder Handbedienung?).", WD[d]);
  eilig = true;
}

void tick() {
  static uint32_t tLast = 0;
  uint32_t jetzt = millis(), ruhe = bus::msSinceCpuByte();
  // Nur in der Buspause: Rechnen und vor allem Speichern (hält beide Kerne an) darf keine Antwort verzögern
  if (jetzt - tLast < 500 || !((ruhe >= 100 && ruhe <= 400) || ruhe > 15000)) return;
  tLast = jetzt;
  if (eilig || (offen && jetzt - tSave > 1800000UL && !bus::active())) return save();   // steuert der ESP, nur bei Änderungen
  if (pruefen) {
    pruefen = false;
    if (folgt && !control::espKanaele()) return abgleich();
  }
  uint8_t k;
  if (!prog::timeValid() || !bus::uhrValue(0x45, &k) || bus::uhrAgeMs(0x45) >= MAX_AGE_MS) return;
  int64_t t = time(nullptr), schritt = t - t % SEK;
  if (t % SEK < SEK / 2 || schritt == s.letzteT) return;   // ab der Mitte des Schritts, einmal (Zeitzone: ganze Vielfache von 5 min)
  int64_t fehlt = (schritt - s.letzteT) / SEK - 1;
  bool wechsel = k != s.letztesK;
  if (!wechsel && fehlt > 0 && fehlt <= LUECKE)
    for (int64_t x = s.letzteT + SEK; x < schritt; x += SEK) merke(x, k);
  merke(schritt, k);
  s.letzteT = schritt;
  s.letztesK = k;
  offen = pruefen = true;
  if (wechsel) {
    LOGF("LERNEN Schaltuhr schaltet: Kanalbyte %02X", k);
    eilig = true;
  }
  bool c = complete();
  if (c && !wasComplete) notice::add(notice::HINWEIS, folgt ? "Programme der Schaltuhr fuer alle 7 Tage gelernt und in die ESP-Programme uebernommen." : "Programme der Schaltuhr fuer alle 7 Tage gelernt. Die ESP-Programme sind von Hand geaendert und bleiben so.");
  wasComplete = c;
}

bool complete() {
  for (int d = 0; d < 7; d++) {
    DayStatus st = day(d);
    if (!st.known || st.unclear) return false;
  }
  return true;
}
int windows(int ch, int d, lern::Fenster *out, int max) { return lern::fenster(s.tag[d], ch, out, max); }
DayStatus day(int d) {
  int n = lern::anzahl(s.tag[d]);
  bool unklar = false;
  for (int c = 0; c < prog::CHANNELS; c++) unklar |= windows(c, d, nullptr, 0) > prog::CLOCK_WINDOWS;
  return {n == lern::SLOTS, unklar, s.anders[d] != 0, s.gleich[d], (uint8_t)(n ? max(1, n * 100 / lern::SLOTS) : 0)};
}

prog::Program learned(int ch) {
  prog::Program p = {};
  for (int d = 0; d < 7; d++) {
    DayStatus st = day(d);
    if (!st.known || st.unclear) continue;
    lern::Fenster f[prog::CLOCK_WINDOWS];
    int n = windows(ch, d, f, prog::CLOCK_WINDOWS);
    for (int i = 0; i < n; i++) p.day[d].w[i] = {(uint16_t)f[i].an, (uint16_t)f[i].ab};
  }
  return p;
}

// Fertig gelernte Tage in die ESP-Programme; geschrieben wird nur bei Unterschieden
static void abgleich() {
  DayStatus st[7];
  for (int d = 0; d < 7; d++) st[d] = day(d);
  for (int c = 0; c < prog::CHANNELS; c++) {
    prog::Program alt = prog::get(c), neu = alt, g = learned(c);
    for (int d = 0; d < 7; d++)
      if (st[d].known && !st[d].unclear) neu.day[d] = g.day[d];
    if (!memcmp(&alt, &neu, sizeof(alt))) continue;
    prog::set(c, neu);
    LOGF("LERNEN Programm Kanal %d von der Schaltuhr uebernommen", c + 1);
  }
}
bool follows() { return folgt; }
static void setzeFolgt(bool an) {
  if (an == folgt) return;
  folgt = an;
  speicher::uchar(prefs, "folgt", an);
  LOGF("LERNEN ESP-Programme %s", an ? "folgen der Schaltuhr" : "von Hand geaendert, folgen nicht mehr");
}
void ownPrograms() { setzeFolgt(false); }
bool adopt() {
  if (control::espKanaele() && !complete()) return false;
  setzeFolgt(true);
  abgleich();
  return true;
}
}  // namespace learn
