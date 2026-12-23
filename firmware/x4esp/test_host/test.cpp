// Reine Logik am PC prüfen: g++ -std=c++17 -Wall -Wextra -I../src test.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include "blink.h"
#include "buszeit.h"
#include "rtc_zeit.h"
#include "rxerr.h"
#include "zeitplan.h"
#include "wlan_liste.h"
#include "uebernahme.h"
#include "wwjetzt.h"
#include "lernlogik.h"
#define CHECK(x) do { if (!(x)) { printf("FEHLER %s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static BlinkDetector lauf(uint32_t t0, uint32_t halb, int wechsel, bool rot, uint32_t prell = 0) {
  BlinkDetector b;
  for (uint32_t t = 0; t < halb * wechsel; t += 5) {
    bool g = (t / halb) & 1;
    if (t % halb < prell) g = (t / 5) & 1;
    b.feed(g, rot && !g, t0 + t);
  }
  return b;
}
static void blinken() {
  CHECK(lauf(1000, 1700, 8, true).on && lauf(1000, 1700, 8, true).redOn);
  CHECK(lauf(1000, 1700, 8, false).on && !lauf(1000, 1700, 8, false).redOn);
  CHECK(lauf(1000, 1700, 8, true, 40).on);                 // prellt
  CHECK(lauf(0xFFFFFFFFu - 6000, 1700, 8, true).on);       // millis()-Überlauf mittendrin
  CHECK(!lauf(1000, 1700, 5, true).on);                    // 4 Wechsel reichen nicht
  CHECK(!lauf(1000, 200, 60, true).on && !lauf(1000, 30, 400, true).on && !lauf(1000, 3000, 12, true).on);
  BlinkDetector b = lauf(1000, 1700, 8, true);
  uint32_t t = 1000 + 1700 * 8;
  for (int i = 0; i < 1000; i++, t += 5) b.feed(true, false, t);
  CHECK(!b.on && !b.redOn);
}
static void fristen() {
  using namespace buszeit;
  CHECK(antwortbar(-379) && antwortbar(-156) && antwortbar(580) && antwortbar(600));   // gemessener Bereich und belegte Grenze
  CHECK(!antwortbar(601) && !antwortbar(980) && !antwortbar(-1501) && !antwortbar(50000));
  CHECK(!schreibpause(0) && !schreibpause(35) && !schreibpause(99) && schreibpause(100) && schreibpause(500) && !schreibpause(501) && !schreibpause(3400) && schreibpause(15001));
}
static void stoerbytes() {
  RxErrorMatcher m;
  CHECK(!m.dropByte(10000, false));
  CHECK(m.dropByte(20000, true));            // Fehler steht schon in der Schlange
  CHECK(!m.dropByte(30000, false));
  CHECK(!m.onError(39000));                  // Fehler zuerst gemeldet
  CHECK(m.dropByte(39800, false));
  CHECK(!m.dropByte(49000, false));
  CHECK(m.onError(49500));                   // Fehler kommt erst nach der Verarbeitung
  CHECK(!m.dropByte(58200, false));          // das nächste Byte bleibt gültig
  CHECK(!m.onError(67500));
  CHECK(!m.dropByte(90000, false));          // alter Fehler trifft kein späteres Byte
}
static void rtcZeit() {
  for (int64_t t = 1767225600; t < 4102444800LL; t += 86400 * 3 + 12345) {   // 2026..2099 gegen die C-Bibliothek
    uint8_t r[7];
    int64_t z = 0;
    rtcz::encode(t, r);
    CHECK(rtcz::decode(r, &z) && z == t);
    time_t x = t;
    tm g;
    gmtime_r(&x, &g);
    CHECK(r[4] == rtcz::toBcd(g.tm_mday) && r[5] == rtcz::toBcd(g.tm_mon + 1) && r[6] == rtcz::toBcd(g.tm_year - 100) && r[3] == (g.tm_wday + 6) % 7 + 1);
  }
  int64_t z;
  uint8_t ff[7] = {255, 255, 255, 255, 255, 255, 255}, null[7] = {};
  CHECK(!rtcz::decode(ff, &z) && !rtcz::decode(null, &z));
}
static void zeitplan() {
  using namespace prog;
  Program p = {};
  p.day[5].w[0] = {22 * 60, 6 * 60};         // Sa 22–6
  p.day[0].w[0] = {6 * 60, 22 * 60};
  CHECK(!activeAt(p, 5, 60) && !activeAt(p, 5, 1319) && activeAt(p, 5, 1320) && activeAt(p, 5, 1439));
  CHECK(activeAt(p, 6, 0) && activeAt(p, 6, 359) && !activeAt(p, 6, 360) && !activeAt(p, 6, 1400));
  CHECK(!activeAt(p, 0, 0) && !activeAt(p, 0, 359) && activeAt(p, 0, 360) && !activeAt(p, 0, 1320));
  Program s = {};
  s.day[6].w[0] = {23 * 60, 60};             // So 23–1 reicht in den Montag
  CHECK(activeAt(s, 0, 59) && !activeAt(s, 0, 60) && !activeAt(s, 6, 30));
  Program g = {};
  g.day[2].w[0] = {0, 1440};
  CHECK(activeAt(g, 2, 0) && activeAt(g, 2, 1439) && !activeAt(g, 3, 0));
}
static void abweichungen() {
  using namespace prog;
  Sonder l[SONDER] = {};
  uint8_t c[6];
  auto code = [&](int s, int d, int m) { sonderCodes(l, d, m, c); return (int)c[s]; };
  CHECK(!sonderLesen("1,3,15,6,10:00-14:00", l));             // Sa Warmwasser 60 °C
  CHECK(code(2, 5, 599) == KEIN_WERT && code(2, 5, 600) == 15 && code(2, 5, 839) == 15 && code(2, 5, 840) == KEIN_WERT);
  CHECK(code(2, 4, 700) == KEIN_WERT && code(2, 6, 700) == KEIN_WERT && code(0, 5, 700) == KEIN_WERT && c[3] == KEIN_WERT && c[4] == KEIN_WERT && c[5] == KEIN_WERT);
  CHECK(sonderLesen("1,3,15,6,10:00-14:00;1,3,9,67,13:59-15:00", l) && code(2, 5, 700) == 15);   // überschneidet sich: alte Liste bleibt
  CHECK(!sonderLesen("1,3,15,6,10:00-14:00;1,3,9,67,14:00-15:00;1,1,9,6,10:00-14:00;0,3,1,6,11:00-12:00", l));   // aneinander, anderer Schalter, aus
  CHECK(code(2, 5, 839) == 15 && code(2, 5, 840) == 9 && code(0, 5, 600) == 9 && code(2, 5, 690) == 15);
  CHECK(!sonderLesen("1,3,0,7,22:00-06:00", l));              // So auf Mo über Mitternacht und Wochenende, Wert 0 = aus
  CHECK(code(2, 6, 1319) == KEIN_WERT && code(2, 6, 1320) == 0 && code(2, 0, 359) == 0 && code(2, 0, 360) == KEIN_WERT && code(2, 6, 100) == KEIN_WERT);
  CHECK(sonderLesen("1,3,0,7,22:00-06:00;1,3,9,1,05:59-07:00", l) && !sonderLesen("1,3,0,7,22:00-06:00;1,3,9,1,06:00-07:00", l));
  CHECK(!sonderLesen("1,2,3,1234567,00:00-24:00", l) && code(1, 3, 0) == 3 && code(1, 6, 1439) == 3);
  CHECK(sonderLesen("1,2,3,1,00:00-24:00;1,2,4,1,12:00-13:00", l) && !sonderLesen("1,2,3,1,00:00-24:00;1,2,4,2,00:00-13:00", l));
  for (const char *x : {"1", "2,3,15,6,10:00-14:00", "1,4,15,6,10:00-14:00", "1,0,15,6,10:00-14:00", "1,3,16,6,10:00-14:00", "1,3,-1,6,10:00-14:00", "1,3,15,,10:00-14:00", "1,3,15,8,10:00-14:00",
                        "1,3,15,6,10:00-10:00", "1,3,15,6,24:00-06:00", "1,3,15,6,10:60-14:00", "1,3,15,6,10:00-24:01", "1,3,15,6,10:00-14:00;", "1,3,15,6,10:00-14:00x", ";"}) CHECK(sonderLesen(x, l));
  CHECK(code(1, 1, 5) == 4);                                  // nach allen Ablehnungen unverändert
  CHECK(!sonderLesen("1,1,1,1,01:00-02:00;1,1,1,1,02:00-03:00;1,1,1,1,03:00-04:00;1,1,1,1,04:00-05:00;1,1,1,1,05:00-06:00;1,1,1,1,06:00-07:00;1,1,1,1,07:00-08:00;1,1,1,1,08:00-09:00", l) && code(0, 0, 539) == 1);
  CHECK(sonderLesen("1,1,1,1,01:00-02:00;1,1,1,1,02:00-03:00;1,1,1,1,03:00-04:00;1,1,1,1,04:00-05:00;1,1,1,1,05:00-06:00;1,1,1,1,06:00-07:00;1,1,1,1,07:00-08:00;1,1,1,1,08:00-09:00;1,1,1,1,09:00-10:00", l));
  CHECK(!sonderLesen("", l) && code(0, 0, 100) == KEIN_WERT);
}
static void wlanListe() {
  using namespace wlanl;
  std::string lang(33, 'x'), pw64(64, 'p');
  CHECK(!*pruefe("Netz", "12345678") && !*pruefe("Offen", "") && !*pruefe(lang.c_str() + 1, pw64.c_str() + 1));
  CHECK(*pruefe("", "12345678") && *pruefe(lang.c_str(), "12345678") && *pruefe("Netz", "kurz") && *pruefe("Netz", pw64.c_str()));
  Liste l = {};
  loesche(l, 0);
  for (const char *n : {"a", "b", "c", "d"}) vorn(l, netz(n, "12345678"));
  CHECK(l.n == 4 && suche(l, "d") == 0 && suche(l, "a") == 3 && gueltig(l));
  vorn(l, l.netz[2]);                        // gespeichertes Netz nach vorn, nichts geht verloren
  CHECK(l.n == 4 && suche(l, "b") == 0 && suche(l, "d") == 1 && suche(l, "c") == 2 && suche(l, "a") == 3);
  vorn(l, netz("e", ""));                    // voll: der letzte fällt weg
  CHECK(l.n == 4 && suche(l, "e") == 0 && suche(l, "a") < 0);
  vorn(l, netz("c", "neuespasswort"));       // gleicher Name: Passwort ersetzt, kein doppelter Eintrag
  CHECK(l.n == 4 && suche(l, "c") == 0 && !strcmp(l.netz[0].pw, "neuespasswort"));
  loesche(l, 1);
  loesche(l, 9);
  CHECK(l.n == 3 && suche(l, "e") < 0 && !l.netz[3].ssid[0] && gueltig(l));
  const uint32_t heim = 0x0A000007, gast = 0x0A000009, ap = 0xC0A80401, apGast = 0xC0A80402;
  CHECK(ausHeimnetz(heim, gast, heim));
  CHECK(!ausHeimnetz(ap, apGast, heim) && !ausHeimnetz(heim, apGast, heim) && !ausHeimnetz(ap, gast, heim));
  CHECK(!ausHeimnetz(0, 0, heim) && !ausHeimnetz(heim, 0, heim) && !ausHeimnetz(heim, gast, 0) && !ausHeimnetz(0, gast, 0));
  Liste kaputt;
  memset(&kaputt, 0xFF, sizeof(kaputt));
  CHECK(!gueltig(kaputt));
  kaputt.n = 1;
  CHECK(!gueltig(kaputt));
  CHECK(json("a\"b\\c\n") == "\"a\\\"b\\\\c\\u000a\"");
}
static void panelUebernahme() {
  const uint8_t panel[6] = {7, 9, 6, 1, 3, 5}, diag[6] = {7, 9, 6, 6, 3, 5};
  uint8_t s[6] = {7, 9, 1, 2, 8, 4}, p = 2;
  auto alt = [&] { return s[2] == 1 && s[3] == 2 && s[4] == 8 && s[5] == 4 && p == 2; };
  using uebernahme::vomPanel;
  CHECK(!vomPanel(false, 1000, 1500, panel, 4, s, &p) && alt());
  CHECK(!vomPanel(true, 1000, 12000, panel, 4, s, &p) && alt());    // Panel zu lange nicht gelesen
  CHECK(!vomPanel(true, 1000, 1500, diag, 4, s, &p) && alt());
  CHECK(vomPanel(true, 1500, 1499, panel, 0xFF, s, &p) && p == 6);   // der Panel-Task war einen Tick jünger
  for (int i = 0; i < 6; i++) CHECK(s[i] == panel[i]);
  CHECK(vomPanel(true, 0xFFFFFF00u, 0x100, panel, 0, s, &p) && p == 0);   // Überlauf von millis()
}
static void lernen() {
  lern::Tag t = {};
  lern::Fenster f[4];
  CHECK(lern::fenster(t, 0, f, 4) == 0 && lern::anzahl(t) == 0);
  for (int i = 174; i < 180; i++) CHECK(!lern::setze(t, i, 0x11));           // 14:30 bis 15:00 gesehen, nur Heizkreis ein
  CHECK(lern::fenster(t, 0, f, 4) == 1 && f[0].an == -1 && f[0].ab == -1);
  CHECK(lern::fenster(t, 2, f, 4) == 0 && lern::fenster(t, 3, f, 4) == 0 && lern::anzahl(t) == 6);
  for (int i = 252; i < 288; i++) lern::setze(t, i, i < 264 ? 0x11 : 0);      // ab 21:00, aus um 22:00; die Lücke dazwischen trennt nicht
  CHECK(lern::fenster(t, 0, f, 4) == 1 && f[0].an == -1 && f[0].ab == 22 * 60);
  for (int i = 0; i < 174; i++) lern::setze(t, i, i >= 72 ? 0x11 : 0);        // nächste Woche der Morgen: ein um 6:00
  CHECK(lern::fenster(t, 0, f, 4) == 1 && f[0].an == 6 * 60 && f[0].ab == 22 * 60 && lern::anzahl(t) == 288 - 72);
  for (int i = 180; i < 252; i++) lern::setze(t, i, 0x11);
  CHECK(lern::anzahl(t) == lern::SLOTS && lern::fenster(t, 0, f, 4) == 1);
  CHECK(!lern::setze(t, 100, 0x11) && lern::setze(t, 100, 0x55) && lern::fenster(t, 2, f, 4) == 1 && f[0].an == 500 && f[0].ab == 505);
  lern::Tag v = {};
  for (int i = 0; i < 288; i++) lern::setze(v, i, i / 20 % 2 ? 0 : 0xFF);     // 8 Zeiträume, der erste ab 0:00
  CHECK(lern::fenster(v, 1, f, 4) == 8 && f[0].an == 0 && f[0].ab == 100 && lern::fenster(v, 1, nullptr, 0) == 8);
  for (int i = 0; i < 288; i++) lern::setze(v, i, 0xFF);
  CHECK(lern::fenster(v, 3, f, 4) == 1 && f[0].an == 0 && f[0].ab == 1440);
}
static void warmwasserJetzt() {
  using namespace wwjetzt;
  CHECK(kanal(0xFF) == 0xCC && kanal(0x00) == 0x44 && kanal(0xBB) == 0x88 + 0x44);   // HK aus, WW ein, Zirkulation bleibt
  Lauf l;
  CHECK(l.s3(9) == 9 && l.schritt(5, 200, 96, true) == Ende::Nein);
  const uint32_t t = 0xFFFFF000u;                                                    // Überlauf von millis()
  l.start(t);
  CHECK(l.an && l.s3(9) == 12 && l.s3(14) == 15 && l.s3(0) == 0);
  CHECK(l.schritt(t + 1000, 90, 96, false) == Ende::Nein && l.s3(9) == 12);
  CHECK(l.schritt(t + 5000, 90, 96, true) == Ende::Nein && l.s3(9) == 9);            // lädt: ab jetzt gilt S3 selbst
  CHECK(l.schritt(t + 64999, 95, 96, false) == Ende::Nein && l.schritt(t + 65000, 96, 96, true) == Ende::Erreicht && !l.an);
  l.start(t);
  l.schritt(t + 1000, 90, 96, true);
  CHECK(l.schritt(t + 60999, 95, 96, false) == Ende::Nein && l.schritt(t + 61000, 95, 96, false) == Ende::Fertig && !l.an);
  l.start(t);
  CHECK(l.schritt(t + ANSTOSS_MS - 1, -1, 96, false) == Ende::Nein && l.s3(9) == 12);
  CHECK(l.schritt(t + ANSTOSS_MS, -1, 96, false) == Ende::Nein && l.s3(9) == 9);     // Anstoß ist befristet
  CHECK(l.schritt(t + START_MS - 1, -1, 96, false) == Ende::Nein && l.schritt(t + START_MS, -1, 96, false) == Ende::StartetNicht && !l.an);
  l.start(t);
  CHECK(l.schritt(t + MAX_MS - 1, 200, -1, true) == Ende::Nein && l.schritt(t + MAX_MS, 200, -1, true) == Ende::Zeit && !l.an);   // Ziel unbekannt
}
int main() {
  warmwasserJetzt();
  fristen();
  lernen();
  panelUebernahme();
  wlanListe();
  blinken();
  stoerbytes();
  rtcZeit();
  zeitplan();
  abweichungen();
  puts("Logiktests ok");
}
