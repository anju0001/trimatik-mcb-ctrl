#include "matrix.h"
#include "config.h"
#include "log.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "soc/gpio_reg.h"

namespace matrix {
// Index = Reihenfolge im Burst: X4-16 (Pumpen) -> X4-22 (S3/S6) -> X4-11 (S1/S4) -> X4-17 (S2/S5)
enum { R16 = 0, R22 = 1, R11 = 2, R17 = 3 };
// Im RAM: rowIsr läuft auch bei abgeschaltetem Flash-Cache (OTA, NVS); Zugriff auf Flash-Daten wäre dort ein Absturz
static const DRAM_ATTR int ROWS[4] = {pin::ROW_Z16, pin::ROW_Z22, pin::ROW_Z11, pin::ROW_Z17};

static volatile int64_t rowT[4];
static volatile int64_t lastEdgeUs = 0;
static TaskHandle_t task;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static Panel panel = {};
static volatile uint32_t hb = 0;
static Diag dg = {};                        // Zähler schreibt nur der Abtast-Task (isr[] die ISR)
static volatile uint32_t isrCnt[4] = {};
static volatile int64_t r16PrevUs = 0;

// Ereignisring: Code 0/1 = Flanke fallend/steigend (ISR), 2 = Abtastung ok (val = Spalten), 3 = verpasst, 4 = gewechselt,
// 5 = zu spät, 6 = Burst übernommen, 7 = Burst ungleich, 8 = Burst unvollständig (val = gesehene Zeilen)
struct Ev {
  uint32_t tUs;
  uint8_t row, code, val, rep;
};
static const int NEV = 256;
static Ev ring[NEV], frozen[NEV];
static volatile uint32_t ringPos = 0;
static uint32_t frozenPos = 0, frozenAtMs = 0, frozenCount = 0;
static portMUX_TYPE evMux = portMUX_INITIALIZER_UNLOCKED;

static inline void IRAM_ATTR evPutIsr(uint32_t t, uint8_t row, uint8_t code, uint8_t val, uint8_t rep) {
  portENTER_CRITICAL_ISR(&evMux);
  ring[ringPos % NEV] = {t, row, code, val, rep};
  ringPos = ringPos + 1;
  portEXIT_CRITICAL_ISR(&evMux);
}
static void evPut(uint8_t row, uint8_t code, uint8_t val, uint8_t rep = 0) {
  uint32_t t = (uint32_t)esp_timer_get_time();
  portENTER_CRITICAL(&evMux);
  ring[ringPos % NEV] = {t, row, code, val, rep};
  ringPos = ringPos + 1;
  portEXIT_CRITICAL(&evMux);
}
static void freeze() {
  portENTER_CRITICAL(&evMux);
  memcpy(frozen, ring, sizeof(ring));
  frozenPos = ringPos;
  portEXIT_CRITICAL(&evMux);
  frozenAtMs = millis();
  frozenCount++;
}
static volatile uint32_t r16GapMaxMs = 0;

static void IRAM_ATTR rowIsr(void *arg) {
  int i = (int)(intptr_t)arg;
  int64_t t = esp_timer_get_time();
  uint32_t lvl = (REG_READ(GPIO_IN_REG) >> ROWS[i]) & 1;   // Zeilen an IO4..7
  evPutIsr((uint32_t)t, i, lvl, 0, 0);
  if (!lvl) return;                                       // fallende Flanke: nur aufzeichnen
  rowT[i] = t;
  lastEdgeUs = t;
  isrCnt[i] = isrCnt[i] + 1;
  if (i == 0) {
    if (r16PrevUs) {
      uint32_t g = (uint32_t)((t - r16PrevUs) / 1000);
      if (g > r16GapMaxMs) r16GapMaxMs = g;
    }
    r16PrevUs = t;
  }
  BaseType_t woken = pdFALSE;
  xTaskNotifyFromISR(task, 1u << i, eSetBits, &woken);
  portYIELD_FROM_ISR(woken);
}

static uint8_t readCols() {
  uint8_t v = 0;
  for (int b = 0; b < 4; b++) {
    v |= gpio_get_level((gpio_num_t)pin::COL_A[b]) << b;
    v |= gpio_get_level((gpio_num_t)pin::COL_B[b]) << (4 + b);
  }
  return v;
}

static void publish(const uint8_t raw[4]) {
  Panel p;
  p.s[0] = raw[R11] & 0x0F;  // S1 Normal
  p.s[3] = raw[R11] >> 4;    // S4 Programm
  p.s[1] = raw[R17] & 0x0F;  // S2 reduziert
  p.s[4] = raw[R17] >> 4;    // S5 Neigung
  p.s[2] = raw[R22] & 0x0F;  // S3 Trinkwasser
  p.s[5] = raw[R22] >> 4;    // S6 Niveau
  p.pumps = (raw[R16] >> 4) & 0x06;
  portENTER_CRITICAL(&mux);
  bool changed = !panel.valid || memcmp(p.s, panel.s, 6) != 0 || p.pumps != panel.pumps;
  p.bursts = panel.bursts + 1;
  p.tMs = millis();
  p.valid = true;
  panel = p;
  portEXIT_CRITICAL(&mux);
  if (changed)
    LOGF("PANEL S1=%u S2=%u S3=%u S4=%u S5=%u S6=%u Pumpen=%02X", p.s[0], p.s[1], p.s[2], p.s[3], p.s[4], p.s[5], p.pumps);
}

// Lücke ohne übernommenen Burst: Zählerstände beim letzten übernommenen Burst, für die Differenz in der Logzeile
static Diag gapBase = {};
static uint32_t gapR16Base = 0;

static uint32_t sum4(const uint32_t a[4]) { return a[0] + a[1] + a[2] + a[3]; }

static void logGap(const char *what, uint32_t ms) {
  Diag d = dg;
  uint32_t r16 = isrCnt[0] - gapR16Base;
  LOGF("PANEL %s %lu ms: X4-16-Flanken %lu, verpasst %lu/%lu/%lu/%lu, gewechselt %lu, zu spaet %lu/%lu/%lu/%lu, unvollst. %lu+%lu, "
       "ungleich %lu+%lu, Weckzeit max %lu us",
       what, ms, r16, d.missed[0] - gapBase.missed[0], d.missed[1] - gapBase.missed[1], d.missed[2] - gapBase.missed[2],
       d.missed[3] - gapBase.missed[3], sum4(d.changed) - sum4(gapBase.changed), d.late[0] - gapBase.late[0],
       d.late[1] - gapBase.late[1], d.late[2] - gapBase.late[2], d.late[3] - gapBase.late[3],
       d.incomplete[0] - gapBase.incomplete[0], d.incomplete[1] - gapBase.incomplete[1], d.mismatch[0] - gapBase.mismatch[0],
       d.mismatch[1] - gapBase.mismatch[1], d.wakeMaxUs);
  if (d.mismatch[0] + d.mismatch[1] != gapBase.mismatch[0] + gapBase.mismatch[1])
    LOGF("PANEL   letzte Ungleichheit neu %02X %02X %02X %02X / vorher %02X %02X %02X %02X", d.lastMisRaw[0], d.lastMisRaw[1],
         d.lastMisRaw[2], d.lastMisRaw[3], d.lastMisPrev[0], d.lastMisPrev[1], d.lastMisPrev[2], d.lastMisPrev[3]);
  if (d.incomplete[0] + d.incomplete[1] != gapBase.incomplete[0] + gapBase.incomplete[1])
    LOGF("PANEL   letzte Unvollstaendigkeit: Zeilen %X, Dauer %lu us", d.lastIncSeen, (unsigned long)d.lastIncUs);
}

static void scanTask(void *) {
  uint8_t raw[4] = {}, prev[4] = {};
  uint8_t seen = 0;
  bool havePrev = false;
  int64_t burstStart = 0, lastR16 = 0;
  int rep = 0;                       // 0 = erster Burst des Zyklus, 1 = Wiederholung (< 300 ms nach dem vorigen)
  uint32_t lastPubMs = millis();
  bool gapLogged = false;
  for (;;) {
    hb = hb + 1;
    uint32_t bits = 0;
    bool got = xTaskNotifyWait(0, UINT32_MAX, &bits, pdMS_TO_TICKS(100)) == pdTRUE;
    uint32_t nowMs = millis();
    if (!got && !gapLogged && nowMs - lastPubMs > 3000) {   // nur in Ruhezeit loggen, nie mitten im Burst
      dg.gaps++;
      freeze();
      logGap("Luecke seit", nowMs - lastPubMs);
      gapLogged = true;
    }
    if (!got) continue;
    int64_t wake = esp_timer_get_time();
    for (int i = 0; i < 4; i++) {
      if (!(bits & (1u << i))) continue;
      uint32_t w = (uint32_t)(wake - rowT[i]);
      if (w > dg.wakeMaxUs) dg.wakeMaxUs = w;
      if (w > cfgc::ROW_SAMPLE_US) dg.wakeLate++;
    }
    for (int i = 0; i < 4; i++) {
      if (!(bits & (1u << i))) continue;
      int64_t target = rowT[i] + cfgc::ROW_SAMPLE_US;
      while (esp_timer_get_time() < target) { /* < 0,6 ms; der Bus-Task hat höhere Priorität und unterbricht */ }
      if (!gpio_get_level((gpio_num_t)ROWS[i])) { dg.missed[i]++; evPut(i, 3, 0); continue; }   // Zeile schon wieder aus: verpasst
      uint8_t v = readCols();
      if (!gpio_get_level((gpio_num_t)ROWS[i])) { dg.changed[i]++; evPut(i, 4, v); continue; }  // während des Lesens gewechselt
      if (esp_timer_get_time() - rowT[i] > 1000) { dg.late[i]++; evPut(i, 5, v); continue; }
      evPut(i, 2, v);    // zu spät (verdrängt)
      if (i == R16) {               // Burst beginnt
        rep = (lastR16 && rowT[i] - lastR16 < 300000) ? 1 : 0;
        lastR16 = rowT[i];
        seen = 0;
        burstStart = rowT[i];
      }
      raw[i] = v;
      seen |= 1u << i;
      if (i == R17) {
        int64_t dur = rowT[i] - burstStart;
        if (seen != 0x0F || dur >= 8000) {
          dg.incomplete[rep]++;
          evPut(i, 8, seen, rep);
          dg.lastIncSeen = seen;
          dg.lastIncUs = (uint32_t)(dur < 0 ? 0 : (dur > 99999999 ? 99999999 : dur));
          seen = 0;
          continue;
        }
        // Burst komplett: übernehmen, wenn er mit dem vorigen übereinstimmt (zwei gleiche Bursts = Schalter steht)
        dg.complete[rep]++;
        if (havePrev && memcmp(raw, prev, 4) == 0) {
          dg.ok[rep]++;
          evPut(i, 6, 0, rep);
          publish(raw);
          uint32_t g = nowMs - lastPubMs;
          if (g > dg.pubGapMaxMs) dg.pubGapMaxMs = g;
          if (gapLogged) logGap("Luecke beendet nach", g);
          lastPubMs = millis();
          gapLogged = false;
          gapBase = dg;
          gapR16Base = isrCnt[0];
        } else if (havePrev) {
          dg.mismatch[rep]++;
          evPut(i, 7, 0, rep);
          memcpy(dg.lastMisRaw, raw, 4);
          memcpy(dg.lastMisPrev, prev, 4);
        }
        memcpy(prev, raw, 4);
        havePrev = true;
        seen = 0;
      }
    }
  }
}

void init() {
  xTaskCreatePinnedToCore(scanTask, "matrix", 3072, nullptr, configMAX_PRIORITIES - 3, &task, 1);
  for (int i = 0; i < 4; i++) {
    gpio_set_intr_type((gpio_num_t)ROWS[i], GPIO_INTR_ANYEDGE);   // fallende Flanken nur für die Aufzeichnung
    gpio_isr_handler_add((gpio_num_t)ROWS[i], rowIsr, (void *)(intptr_t)i);
  }
}

Panel get() {
  portENTER_CRITICAL(&mux);
  Panel p = panel;
  portEXIT_CRITICAL(&mux);
  return p;
}

uint32_t msSinceRowEdge() { return (uint32_t)((esp_timer_get_time() - lastEdgeUs) / 1000); }
uint32_t heartbeat() { return hb; }

Diag diag() {
  Diag d = dg;   // Momentaufnahme ohne Sperre: einzelne Zähler können um 1 versetzt sein
  for (int i = 0; i < 4; i++) d.isr[i] = isrCnt[i];
  d.r16GapMaxMs = r16GapMaxMs;
  return d;
}
}  // namespace matrix

namespace matrix {
String trace(bool fr) {
  static Ev buf[NEV];
  uint32_t pos, at = 0, cnt = 0;
  portENTER_CRITICAL(&evMux);
  if (fr) {
    memcpy(buf, frozen, sizeof(buf));
    pos = frozenPos;
  } else {
    memcpy(buf, ring, sizeof(buf));
    pos = ringPos;
  }
  portEXIT_CRITICAL(&evMux);
  if (fr) { at = frozenAtMs; cnt = frozenCount; }
  static const char *ROWN[4] = {"16", "22", "11", "17"};
  static const char *CODE[9] = {"fall", "steig", "ok", "verpasst", "gewechselt", "zu_spaet", "UEBERNOMMEN", "UNGLEICH", "UNVOLLST"};
  String o;
  o.reserve(NEV * 32);
  if (fr) o += "# eingefroren bei millis " + String(at) + ", Luecke Nr. " + String(cnt) + "\n";
  o += "# t_us(relativ)  dt_us  Zeile  Ereignis  Wert\n";
  uint32_t n = pos < NEV ? pos : NEV, start = pos - n, t0 = 0, tp = 0;
  for (uint32_t k = 0; k < n; k++) {
    const Ev &e = buf[(start + k) % NEV];
    if (k == 0) t0 = tp = e.tUs;
    char line[64];
    snprintf(line, sizeof(line), "%9lu %7lu  %s  %s  %02X%s\n", (unsigned long)(e.tUs - t0), (unsigned long)(e.tUs - tp),
             ROWN[e.row & 3], e.code < 9 ? CODE[e.code] : "?", e.val, e.code >= 6 ? (e.rep ? " wdh" : " erst") : "");
    o += line;
    tp = e.tUs;
  }
  return o;
}
}  // namespace matrix
