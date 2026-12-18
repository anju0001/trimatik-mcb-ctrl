// Reine Logik am PC prüfen: g++ -std=c++17 -Wall -Wextra -I../src test.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include "blink.h"
#include "rtc_zeit.h"
#include "rxerr.h"
#include "zeitplan.h"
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
int main() {
  blinken();
  stoerbytes();
  rtcZeit();
  zeitplan();
  puts("Logiktests ok");
}
