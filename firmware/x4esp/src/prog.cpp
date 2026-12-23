#include "prog.h"
#include <Preferences.h>
#include <time.h>
#include "esp_sntp.h"
#include "rtc.h"
#include "log.h"
#include "speicher.h"

namespace prog {
static Program progs[CHANNELS];
static Sonder sonder[SONDER];
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static Preferences prefs;
static bool wasValid = false;
static Mode pmode = Mode::Original;
static const char *WD[7] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};
static const char *CH[CHANNELS] = {"HK A", "HK B", "Warmwasser", "Zirkulation"};

static void defaults(Program &p) {
  memset(&p, 0, sizeof(p));
  for (int d = 0; d < 7; d++) p.day[d].w[0] = {6 * 60, 22 * 60};
}

void init() {
  prefs.begin("prog", false);
  for (int c = 0; c < CHANNELS; c++) {
    char key[4] = {'p', char('0' + c), 0};
    if (prefs.getBytes(key, &progs[c], sizeof(Program)) != sizeof(Program)) defaults(progs[c]);
  }
  if (prefs.getBytes("sonder", sonder, sizeof(sonder)) != sizeof(sonder)) memset(sonder, 0, sizeof(sonder));
  pmode = prefs.getUChar("mode", 0) ? Mode::Erweitert : Mode::Original;
  // Mitteleuropa mit Sommerzeit; NTP läuft im Hintergrund, sobald WLAN da ist
  sntp_set_time_sync_notification_cb([](struct timeval *) { rtc::timeSynced(); });
  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.nist.gov");
}

bool timeValid() {
  time_t t = time(nullptr);
  bool v = t > TIME_MIN;
  if (v != wasValid) {
    wasValid = v;
    LOGF("ZEIT %s", v ? "gueltig" : "ungueltig -> Kanaele von der Schaltuhr");
  }
  return v;
}

static bool jetzt(int *d, uint16_t *m) {
  if (!timeValid()) return false;
  time_t t = time(nullptr);
  struct tm lt;
  localtime_r(&t, &lt);
  *d = (lt.tm_wday + 6) % 7;   // tm: 0 = Sonntag -> 0 = Montag
  *m = lt.tm_hour * 60 + lt.tm_min;
  return true;
}

bool kanal(uint8_t *out) {
  int d;
  uint16_t m;
  if (!jetzt(&d, &m)) return false;
  uint8_t k = 0;
  portENTER_CRITICAL(&mux);
  for (int c = 0; c < CHANNELS; c++)
    if (activeAt(progs[c], d, m)) k |= CH_BITS[c];
  portEXIT_CRITICAL(&mux);
  *out = k;
  return true;
}

void abweichend(uint8_t codes[6]) {
  int d;
  uint16_t m;
  memset(codes, KEIN_WERT, 6);
  if (!jetzt(&d, &m)) return;
  portENTER_CRITICAL(&mux);
  sonderCodes(sonder, d, m, codes);
  portEXIT_CRITICAL(&mux);
}

bool setSonder(const String &liste, String *why) {
  Sonder l[SONDER];
  if (const char *grund = sonderLesen(liste.c_str(), l)) {
    if (why) *why = grund;
    return false;
  }
  portENTER_CRITICAL(&mux);
  memcpy(sonder, l, sizeof(l));
  portEXIT_CRITICAL(&mux);
  speicher::bytes(prefs, "sonder", l, sizeof(l));
  LOGF("ABWEICHUNGEN gespeichert: %s", liste.length() ? liste.c_str() : "keine");
  return true;
}

String sonderJson() {
  Sonder l[SONDER];
  portENTER_CRITICAL(&mux);
  memcpy(l, sonder, sizeof(l));
  portEXIT_CRITICAL(&mux);
  String j = "[";
  for (const Sonder &s : l) {
    if (!s.tage) continue;
    char tage[8] = "", b[48];
    int n = 0;
    for (int d = 0; d < 7; d++)
      if (s.tage >> d & 1) tage[n++] = '1' + d;
    tage[n] = 0;
    snprintf(b, sizeof(b), "\"%u,%u,%u,%s,%02u:%02u-%02u:%02u\"", s.an, s.schalter + 1, s.code, tage, s.on / 60, s.on % 60, s.off / 60, s.off % 60);
    if (j.length() > 1) j += ",";
    j += b;
  }
  return j + "]";
}

Program get(int ch) {
  Program p;
  portENTER_CRITICAL(&mux);
  p = progs[ch];
  portEXIT_CRITICAL(&mux);
  return p;
}

void set(int ch, const Program &p) {
  if (ch < 0 || ch >= CHANNELS) return;
  portENTER_CRITICAL(&mux);
  progs[ch] = p;
  portEXIT_CRITICAL(&mux);
  char key[4] = {'p', char('0' + ch), 0};
  speicher::bytes(prefs, key, &p, sizeof(Program));
  LOGF("PROGRAMM Kanal %d gespeichert", ch);
}

Mode mode() { return pmode; }

static int windowsUsed(const Day &d) {
  int n = 0;
  for (const Window &w : d.w)
    if (w.on != w.off) n++;
  return n;
}

bool setMode(Mode m, String *why) {
  if (m == Mode::Original) {
    String bad;
    for (int c = 0; c < CHANNELS; c++) {
      Program p = get(c);
      for (int d = 0; d < 7; d++) {
        bool over = windowsUsed(p.day[d]) > CLOCK_WINDOWS;
        for (const Window &w : p.day[d].w)
          if (w.on != w.off && w.on > w.off) over = true;   // über Mitternacht kann die Uhr nicht
        if (over) bad += String(bad.length() ? ", " : "") + CH[c] + " " + WD[d];
      }
    }
    if (bad.length()) {
      if (why) *why = "Diese Programme passen nicht ins Uhrmodell (max. 4 Zeitraeume, 0-24 Uhr): " + bad;
      return false;
    }
  }
  pmode = m;
  speicher::uchar(prefs, "mode", (uint8_t)m);
  LOGF("EINST Programmmodus %s", m == Mode::Original ? "Original" : "Erweitert");
  return true;
}

bool setDays(int ch, uint8_t dayMask, const Window *w, int n, String *why) {
  dayMask &= 0x7F;
  if (ch < 0 || ch >= CHANNELS || dayMask == 0) { if (why) *why = "Kanal oder Tage ungueltig"; return false; }
  int maxW = pmode == Mode::Original ? CLOCK_WINDOWS : WINDOWS;
  if (n > maxW) { if (why) *why = "Hoechstens " + String(maxW) + " Zeitraeume je Tag"; return false; }
  for (int i = 0; i < n; i++) {
    if (w[i].on > 1440 || w[i].off > 1440 || w[i].on == w[i].off) { if (why) *why = "Zeitraum ungueltig"; return false; }
    if (w[i].on > w[i].off && pmode == Mode::Original) {   // erweitert: über Mitternacht erlaubt (z. B. 22:00-06:00)
      if (why) *why = "Originalmodus: AUS muss nach AN liegen (Zeitraum innerhalb 0-24 Uhr)";
      return false;
    }
  }
  if (pmode == Mode::Original && dayMask != 0x7F && (dayMask & (dayMask - 1))) {
    if (why) *why = "Originalmodus: nur ein einzelner Tag oder die ganze Woche (Tagesgruppen im erweiterten Modus)";
    return false;
  }
  Program p = get(ch);
  Day day = {};
  for (int i = 0; i < n; i++) day.w[i] = w[i];
  for (int d = 0; d < 7; d++)
    if (dayMask & (1u << d)) p.day[d] = day;
  set(ch, p);
  return true;
}

static String fmtNow(bool date) {
  if (!timeValid()) return "--";
  static const char *wd[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
  time_t t = time(nullptr);
  struct tm lt;
  localtime_r(&t, &lt);
  char b[40];
  if (date) snprintf(b, sizeof(b), "%s %02d.%02d. %02d:%02d", wd[lt.tm_wday], lt.tm_mday, lt.tm_mon + 1, lt.tm_hour, lt.tm_min);
  else snprintf(b, sizeof(b), "%s %02d:%02d", wd[lt.tm_wday], lt.tm_hour, lt.tm_min);
  return b;
}
String nowText() { return fmtNow(false); }
String stampText() { return fmtNow(true); }
}  // namespace prog
