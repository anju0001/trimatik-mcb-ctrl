#include "hist.h"
#include "bus.h"
#include "control.h"
#include "temp.h"

namespace hist {
static constexpr int NS = 6;                 // Temperaturreihen, dazu Brenner in %
static constexpr int16_t NONE = INT16_MIN;
static const char *NAMES[NS] = {"aussen", "kessel", "speicher", "mischer", "vorlauf", "ruecklauf"};
struct Row { int16_t v[NS]; int16_t brenner; };   // Zehntelgrad bzw. %

static Row day[720], week[672];
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

struct Series {
  Row *buf;
  int size;
  uint32_t stepMs;
  uint32_t tStart;       // Beginn des laufenden Mittelungsfensters
  uint32_t written;      // insgesamt geschriebene Zeilen
  int32_t sum[NS + 1];
  uint16_t cnt[NS + 1];
};
static Series ser[2] = {{day, 720, 120000, 0, 0, {}, {}}, {week, 672, 900000, 0, 0, {}, {}}};

static void sample(int16_t out[NS + 1]) {
  for (int i = 0; i <= NS; i++) out[i] = NONE;
  // In den S4-Diagnosestellungen tragen 1F 3n Sollwerte, 1F 25 keinen Relaisstatus
  bool live = bus::msSinceCpuByte() < 15000 && control::effective().s[3] < 6;
  uint8_t v;
  if (live) {
    if (bus::cpuValue(0x31, &v) && v != 0xFF) out[0] = (int8_t)v * 10 / 4;   // Außen: vorzeichenbehaftet /4
    const uint8_t el[3] = {0x33, 0x35, 0x32};
    for (int i = 0; i < 3; i++)
      if (bus::cpuValue(el[i], &v) && v != 0xFF) out[1 + i] = v * 5;         // /2
    if (bus::cpuValue(0x25, &v)) out[NS] = (v & 0x01) ? 100 : 0;
  }
  float c;
  if (temp::value("vorlauf", &c)) out[4] = lroundf(c * 10);
  if (temp::value("ruecklauf", &c)) out[5] = lroundf(c * 10);
}

void tick() {
  static uint32_t tLast = 0;
  uint32_t now = millis();
  if (now - tLast < 10000) return;
  tLast = now;
  int16_t s[NS + 1];
  sample(s);
  for (Series &r : ser) {
    for (int i = 0; i <= NS; i++)
      if (s[i] != NONE) { r.sum[i] += s[i]; r.cnt[i]++; }
    if (now - r.tStart < r.stepMs) continue;
    Row row;
    for (int i = 0; i <= NS; i++) {
      int16_t m = r.cnt[i] ? (int16_t)(r.sum[i] / r.cnt[i]) : NONE;
      if (i < NS) row.v[i] = m; else row.brenner = m;
      r.sum[i] = 0;
      r.cnt[i] = 0;
    }
    portENTER_CRITICAL(&mux);
    r.buf[r.written % r.size] = row;
    r.written++;
    r.tStart += r.stepMs;    // kein Wegdriften der Fenster
    portEXIT_CRITICAL(&mux);
  }
}

static void num(String &j, int16_t v, bool tenth) {
  if (v == NONE) { j += "null"; return; }
  if (!tenth) { j += v; return; }
  if (v < 0) { j += '-'; v = -v; }
  j += v / 10;
  j += '.';
  j += v % 10;
}

String json(bool wk) {
  Series &r = ser[wk ? 1 : 0];
  portENTER_CRITICAL(&mux);
  uint32_t end = r.written, t = r.tStart;
  portEXIT_CRITICAL(&mux);
  uint32_t n = end < (uint32_t)r.size ? end : r.size;
  String j;
  j.reserve(200 + n * 44);
  j += "{\"schritt_s\":" + String(r.stepMs / 1000) + ",\"alter_s\":" + String((millis() - t) / 1000) + ",\"reihen\":[";
  for (const char *nm : NAMES) j += String("\"") + nm + "\",";
  j += "\"brenner\"],\"werte\":[";
  for (uint32_t i = end - n; i != end; i++) {   // älteste zuerst
    Row row;
    portENTER_CRITICAL(&mux);
    row = r.buf[i % r.size];
    portEXIT_CRITICAL(&mux);
    if (i != end - n) j += ',';
    j += '[';
    for (int k = 0; k < NS; k++) { num(j, row.v[k], true); j += ','; }
    num(j, row.brenner, false);
    j += ']';
  }
  return j + "]}";
}
}  // namespace hist
