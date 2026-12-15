#include "matrix.h"
#include "config.h"
#include "log.h"
#include "driver/gpio.h"
#include "esp_timer.h"

namespace matrix {
// Index = Reihenfolge im Burst: X4-16 (Pumpen) -> X4-22 (S3/S6) -> X4-11 (S1/S4) -> X4-17 (S2/S5)
enum { R16 = 0, R22 = 1, R11 = 2, R17 = 3 };
static const int ROWS[4] = {pin::ROW_Z16, pin::ROW_Z22, pin::ROW_Z11, pin::ROW_Z17};

static volatile int64_t rowT[4];
static volatile int64_t lastEdgeUs = 0;
static TaskHandle_t task;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static Panel panel = {};
static volatile uint32_t hb = 0;

static void IRAM_ATTR rowIsr(void *arg) {
  int i = (int)(intptr_t)arg;
  int64_t t = esp_timer_get_time();
  rowT[i] = t;
  lastEdgeUs = t;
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

static void scanTask(void *) {
  uint8_t raw[4] = {}, prev[4] = {};
  uint8_t seen = 0;
  bool havePrev = false;
  int64_t burstStart = 0;
  for (;;) {
    hb = hb + 1;
    uint32_t bits = 0;
    if (xTaskNotifyWait(0, UINT32_MAX, &bits, pdMS_TO_TICKS(100)) != pdTRUE) continue;
    for (int i = 0; i < 4; i++) {
      if (!(bits & (1u << i))) continue;
      int64_t target = rowT[i] + cfgc::ROW_SAMPLE_US;
      while (esp_timer_get_time() < target) { /* < 0,6 ms; der Bus-Task hat höhere Priorität und unterbricht */ }
      if (!gpio_get_level((gpio_num_t)ROWS[i])) continue;           // Zeile schon wieder aus: verpasst
      uint8_t v = readCols();
      if (!gpio_get_level((gpio_num_t)ROWS[i])) continue;           // während des Lesens gewechselt: verwerfen
      if (esp_timer_get_time() - rowT[i] > 1000) continue;          // zu spät (verdrängt), nicht mehr sicher im Fenster
      if (i == R16) {               // Burst beginnt
        seen = 0;
        burstStart = rowT[i];
      }
      raw[i] = v;
      seen |= 1u << i;
      if (i == R17 && seen == 0x0F && rowT[i] - burstStart < 8000) {
        // Burst komplett: übernehmen, wenn er mit dem vorigen übereinstimmt (zwei gleiche Bursts = Schalter steht)
        if (havePrev && memcmp(raw, prev, 4) == 0) publish(raw);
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
    gpio_set_intr_type((gpio_num_t)ROWS[i], GPIO_INTR_POSEDGE);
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
}  // namespace matrix
