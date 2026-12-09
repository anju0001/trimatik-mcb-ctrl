#include "learn.h"
#include <Preferences.h>
#include <time.h>
#include "bus.h"
#include "log.h"
#include "notice.h"

namespace learn {
struct Store {
  prog::Day days[prog::CHANNELS][7];
  DayStatus st[7];
};
static Store s;
static Preferences prefs;
static bool wasComplete = false;

// laufender Tag
static int curDay = -1;
static bool observing = false;            // seit 0:00 lückenlos beobachtet
static uint8_t startK = 0, lastK = 0;
static constexpr int MAXT = 24;
static struct { uint16_t m; uint8_t k; } trans[MAXT];
static int nTrans = 0;
static bool overflow = false;
static constexpr uint32_t MAX_AGE_MS = 15000;   // länger keine Uhrantwort = Lücke

void init() {
  prefs.begin("learn", false);
  if (prefs.getBytes("s", &s, sizeof(s)) != sizeof(s)) memset(&s, 0, sizeof(s));
  wasComplete = complete();
}

static void save() { prefs.putBytes("s", &s, sizeof(s)); }

void reset() {
  memset(&s, 0, sizeof(s));
  save();
  observing = false;
  wasComplete = false;
  LOGF("LERNEN zurueckgesetzt");
}

// Zeiträume eines Kanals aus Anfangszustand und Wechseln; false bei > 4 Zeiträumen
static bool buildDay(uint8_t bits, prog::Day &out) {
  memset(&out, 0, sizeof(out));
  int n = 0;
  bool on = startK & bits;
  uint16_t from = 0;
  for (int i = 0; i < nTrans; i++) {
    bool now = trans[i].k & bits;
    if (now == on) continue;
    if (on) {
      if (n >= prog::CLOCK_WINDOWS) return false;
      out.w[n++] = {from, trans[i].m};
    } else {
      from = trans[i].m;
    }
    on = now;
  }
  if (on) {
    if (n >= prog::CLOCK_WINDOWS) return false;
    out.w[n++] = {from, 1440};   // bis 24:00
  }
  return true;
}

static void finishDay(int d) {
  prog::Day nd[prog::CHANNELS];
  bool unclear = overflow;
  for (int c = 0; c < prog::CHANNELS; c++)
    if (!buildDay(prog::CH_BITS[c], nd[c])) unclear = true;
  DayStatus &st = s.st[d];
  static const char *WD[7] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};
  if (unclear) {
    st.unclear = true;
    LOGF("LERNEN %s unklar (mehr als 4 Zeitraeume, Handbedienung?)", WD[d]);
  } else {
    bool same = st.known;
    for (int c = 0; c < prog::CHANNELS && same; c++) same = memcmp(&nd[c], &s.days[c][d], sizeof(prog::Day)) == 0;
    st.differs = st.known && !same;
    st.confirmed = same ? (st.confirmed < 255 ? st.confirmed + 1 : 255) : 1;
    st.known = true;
    st.unclear = false;
    for (int c = 0; c < prog::CHANNELS; c++) s.days[c][d] = nd[c];
    LOGF("LERNEN %s %s (%u x gleich)", WD[d], st.differs ? "ABWEICHEND zur Vorwoche" : "gelernt", st.confirmed);
    if (st.differs)
      notice::add(notice::HINWEIS, "Schaltuhr-Programm %s weicht von der Vorwoche ab (geaendert oder Handbedienung?).", WD[d]);
  }
  save();
  bool c = complete();
  if (c && !wasComplete)
    notice::add(notice::HINWEIS, "Programme der Schaltuhr fuer alle 7 Tage gelernt. In den Einstellungen uebernehmen.");
  wasComplete = c;
}

void tick() {
  static uint32_t tLast = 0;
  if (millis() - tLast < 500) return;
  tLast = millis();
  uint8_t k;
  bool fresh = bus::uhrValue(0x45, &k) && bus::uhrAgeMs(0x45) < MAX_AGE_MS;
  if (!prog::timeValid() || !fresh) {
    if (observing) LOGF("LERNEN Luecke -> aktueller Tag zaehlt nicht");
    observing = false;
    curDay = -1;
    return;
  }
  time_t t = time(nullptr);
  struct tm lt;
  localtime_r(&t, &lt);
  int d = (lt.tm_wday + 6) % 7;
  uint16_t m = lt.tm_hour * 60 + lt.tm_min;
  if (d != curDay) {
    if (curDay >= 0 && observing) finishDay(curDay);
    // neuer Tag: vollständig nur, wenn wir den Tageswechsel selbst gesehen haben
    observing = curDay >= 0;
    curDay = d;
    startK = lastK = k;
    nTrans = 0;
    overflow = false;
    return;
  }
  if (k != lastK) {
    if (nTrans < MAXT) trans[nTrans++] = {m, k};
    else overflow = true;
    lastK = k;
  }
}

bool complete() {
  for (int d = 0; d < 7; d++)
    if (!s.st[d].known || s.st[d].unclear) return false;
  return true;
}

DayStatus day(int d) { return s.st[d]; }

prog::Program learned(int ch) {
  prog::Program p;
  for (int d = 0; d < 7; d++) p.day[d] = s.days[ch][d];
  return p;
}

bool adopt() {
  if (!complete()) return false;
  for (int c = 0; c < prog::CHANNELS; c++) prog::set(c, learned(c));
  notice::add(notice::HINWEIS, "Gelernte Schaltuhr-Programme in die ESP-Programme uebernommen.");
  return true;
}
}  // namespace learn
