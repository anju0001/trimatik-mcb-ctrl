#include "bus.h"
#include "buszeit.h"
#include "codier.h"
#include "config.h"
#include "control.h"
#include "hw.h"
#include "log.h"
#include "notice.h"
#include "rxerr.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"

namespace bus {
static constexpr uart_port_t U_CPU = UART_NUM_1, U_UHR = UART_NUM_2;
static QueueHandle_t qCpu, qUhr;
static volatile bool isActive = false;

static uint8_t uhrVal[256], cpuVal[256];
static bool uhrHas[256], cpuHas[256];
static int64_t uhrT[256];                   // µs seit Start (64 Bit: kein Überlauf nach 49,7 Tagen)
static int64_t cpuT[256];                  // Zeitpunkt der letzten Meldung je Element
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

static volatile int64_t lastCpuByteUs = 0;
static volatile int pendingAddr = -1;      // letzte Abfrage 0F xx (für die Zuordnung der Uhrantwort)
static volatile int64_t pendingUs = 0;
static volatile uint32_t hb = 0;
static Stats st = {};
static int64_t answered7FUs = 0;
// Startbit-Erfassung an IO16 (B von der CPU): fallende Flanke ≥ 9 ms nach dem letzten Startbit = neues Byte
static constexpr int64_t FRAME_US = 9167;   // 11 Bit bei 1200 Bd (8E1)
static volatile int64_t bStartUs = 0;
static int64_t latQEndUs = 0;                // Ende Stoppbit der beantworteten Abfrage (0 = keine Messung offen)
static int64_t latSum = 0;
static volatile int64_t probeUs = 0;
static uint32_t tLatNotice = 0;

static void IRAM_ATTR bEdgeIsr(void *) {
  int64_t t = esp_timer_get_time();
  if (t - bStartUs >= 9000) bStartUs = t;
}

// Antwortzeit beim Senden erfassen (Zeitstempel vor uart_write_bytes; der UART beginnt sofort mit dem Startbit)
static void latencyRecord(int64_t txUs, int64_t qEndUs) {
  int32_t lat = (int32_t)(txUs - qEndUs);
  st.latCount++;
  latSum += lat;
  st.latAvgUs = (int32_t)(latSum / (int64_t)st.latCount);
  if (st.latCount == 1 || lat < st.latMinUs) st.latMinUs = lat;
  if (st.latCount == 1 || lat > st.latMaxUs) st.latMaxUs = lat;
}
// Verspätet (z. B. hielt Flash-Schreiben beide Kerne an): schweigen. Die CPU könnte die Antwort sonst der nächsten Abfrage zuordnen.
static void lasseAus(uint8_t addr, int64_t us) {
  st.lateDrop++;
  st.unanswered++;
  LOGF("ANTWORT ausgelassen: Abfrage 0F %02X, %ld us nach dem Stoppbit", addr, (long)us);
  if (us <= buszeit::SPAET_US) return;
  st.latOver++;
  if (millis() - tLatNotice > 3600000UL || tLatNotice == 0) {
    tLatNotice = millis();
    notice::add(notice::HINWEIS, "Antwort an die Regelung ausgelassen, sie kaeme zu spaet (%ld us nach dem Stoppbit, Grenze 600 us).", (long)us);
  }
}

// Erscheint die Antwort auf der Leitung? Irgendeine Flanke an IO48 binnen 20 ms genügt (PWM-Spitzen machen das
// bei angezogenen Relais unscharf; den eigentlichen Nachweis liefert der Prüfimpuls)
static void latencyCheck() {
  if (!latQEndUs) return;
  if (hw::firstEchoUs()) {
    latQEndUs = 0;
  } else if (esp_timer_get_time() - latQEndUs > 20000) {
    latQEndUs = 0;
    st.latNoEdge++;
  }
}

static void probeWatch(bool suspicious) {
  if (suspicious && probeUs && esp_timer_get_time() - probeUs < 200000) {
    st.probeSuspect++;
    LOGF("PRUEFIMPULS: Auffaelligkeit der CPU kurz danach (Nr. %lu)", (unsigned long)st.probeSuspect);
  }
}

static void uartSetup(uart_port_t u, int tx, int rx, QueueHandle_t *q) {
  uart_config_t c = {};
  c.baud_rate = 1200;
  c.data_bits = UART_DATA_8_BITS;
  c.parity = UART_PARITY_EVEN;
  c.stop_bits = UART_STOP_BITS_1;
  c.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  c.source_clk = UART_SCLK_DEFAULT;
  ESP_ERROR_CHECK(uart_driver_install(u, 512, 0, 32, q, 0));
  ESP_ERROR_CHECK(uart_param_config(u, &c));
  // Invertierung VOR der Pinzuordnung: Ruhepegel des TX-Pins = LOW = Transistor aus = Leitung frei
  ESP_ERROR_CHECK(uart_set_line_inverse(u, UART_SIGNAL_TXD_INV));
  ESP_ERROR_CHECK(uart_set_pin(u, tx, rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
  // uart_set_pin schaltet am RX-Pin den internen Pull-up ein: gegen den Teiler (66,7 kΩ) läge Low bei ≈ 2 V -> aus
  gpio_set_pull_mode((gpio_num_t)rx, GPIO_FLOATING);
  // Jedes Byte sofort melden (Standard-Timeout wären ≈ 8 ms bei 1200 Bd, Antwortfenster nur ≈ 0,6 ms)
  uart_set_rx_full_threshold(u, 1);
  uart_set_rx_timeout(u, 1);
}

// ---------- Telegramm-Parser (Kopf 0F = Abfrage + 1 Byte, 1F/3F/5F = Meldung + 2 Byte, sonst Einzelbyte) ----------
struct Parser {
  uint8_t buf[3];
  uint8_t n = 0, need = 0;
  int64_t lastUs = 0;
  // gibt Länge eines fertigen Telegramms zurück (0 = noch nicht fertig)
  int feed(uint8_t b, int64_t now) {
    if (now - lastUs > (int64_t)cfgc::TELEGRAM_GAP_US) n = need = 0;
    lastUs = now;
    if (need == 0) {
      buf[0] = b;
      n = 1;
      if (b == 0x0F) need = 1;
      else if (b == 0x1F || b == 0x3F || b == 0x5F) need = 2;
      else return 1;                    // z. B. 00 am Zyklusanfang
      return 0;
    }
    buf[n++] = b;
    if (--need == 0) return n;
    return 0;
  }
};

static bool answerFor(uint8_t addr, uint8_t *v) {
  if (codier::answer(addr, v)) return true;   // Expertenmodus schreibt gerade
  bool have;
  portENTER_CRITICAL(&mux);
  have = uhrHas[addr];
  *v = uhrVal[addr];
  if (!have && addr >= 0x64 && addr <= 0x67 && cpuHas[addr]) {   // Codierung: notfalls aus 1F 6x der CPU
    have = true;
    *v = cpuVal[addr];
  }
  portEXIT_CRITICAL(&mux);
  if (addr == 0x7F && !have) { *v = 0x80; have = true; }       // Uhr da, Normalbetrieb (nie eigenes 84)
  if (addr == 0x45) return control::kanalAnswer(v);   // ESP-Programme (Uhr-Kanalbyte nur als Rückfall)
  return have;
}

static void onCpuByte(uint8_t b, Parser &p) {
  int64_t now = esp_timer_get_time();
  lastCpuByteUs = now;
  st.cpuBytes++;
  if (answered7FUs) {
    uint32_t g = (uint32_t)((now - answered7FUs) / 1000);
    st.gap7F = g;
    (g >= 30 ? st.accepted : st.ignored)++;
    answered7FUs = 0;
  }
  bool act = isActive;
  bool queryDone = (p.need == 1 && p.n == 1 && p.buf[0] == 0x0F) && (now - p.lastUs <= (int64_t)cfgc::TELEGRAM_GAP_US);
  int64_t qEnd = bStartUs + FRAME_US;   // Startflanke dieses Bytes + 11 Bit
  if (queryDone && act && !buszeit::antwortbar(now - qEnd)) {
    lasseAus(b, now - qEnd);
  } else if (queryDone && act) {
    // ZUERST antworten (Fenster ≈ 0,6 ms nach dem Stoppbit), dann weiterreichen
    uint8_t v;
    if (answerFor(b, &v)) {
      hw::armEcho();   // nur Anwesenheit der Antwort an IO48 (Zeit nicht: PWM-Spitzen, M10)
      int64_t txUs = esp_timer_get_time();
      if (txUs - qEnd > buszeit::SPAET_US) {   // noch einmal unmittelbar vor dem Senden
        codier::nichtGesendet(b);
        lasseAus(b, txUs - qEnd);
      } else {
        uart_write_bytes(U_CPU, (const char *)&v, 1);
        latQEndUs = qEnd;
        latencyRecord(txUs, qEnd);
        st.answers++;
        if (b == 0x7F) answered7FUs = now;
      }
    } else {
      st.unanswered++;
    }
  }
  // Die Quittung 5F 7F 80 gilt beim Schreiben der Codierung dem ESP, nicht der Uhr
  bool frisch = p.need == 0 || now - p.lastUs > (int64_t)cfgc::TELEGRAM_GAP_US;
  bool quittung = codier::busy() && (frisch ? b == 0x5F : p.buf[0] == 0x5F);
  if (act && !quittung) {
    uart_write_bytes(U_UHR, (const char *)&b, 1);
    st.forwarded++;
  }
  int len = p.feed(b, now);
  if (len == 1 || (len == 0 && p.n == 1)) probeWatch(b != 0x00 && b != 0x0F && b != 0x1F && b != 0x3F && b != 0x5F);
  if (len == 2 && p.buf[0] == 0x0F) {
    pendingAddr = p.buf[1];
    pendingUs = now;
  } else if (len == 3 && (p.buf[0] == 0x1F || p.buf[0] == 0x3F)) {
    portENTER_CRITICAL(&mux);
    bool changed = !cpuHas[p.buf[1]] || cpuVal[p.buf[1]] != p.buf[2];
    cpuVal[p.buf[1]] = p.buf[2];
    cpuHas[p.buf[1]] = true;
    cpuT[p.buf[1]] = now;
    portEXIT_CRITICAL(&mux);
    if (changed || p.buf[0] == 0x3F) LOGF("B %02X %02X %02X", p.buf[0], p.buf[1], p.buf[2]);
  } else if (len == 3) {
    if (p.buf[0] == 0x5F) codier::onAck();
    LOGF("B %02X %02X %02X", p.buf[0], p.buf[1], p.buf[2]);   // 5F 7F 80 = Quittung Codierebene
  }
}

static void onUhrByte(uint8_t b) {
  int64_t now = esp_timer_get_time();
  st.uhrBytes++;
  int a = pendingAddr;
  if (a >= 0 && now - pendingUs < (int64_t)cfgc::ANSWER_MATCH_US) {
    pendingAddr = -1;
    codier::uhrOverride(a, &b);
    portENTER_CRITICAL(&mux);
    bool changed = !uhrHas[a] || uhrVal[a] != b;
    uhrVal[a] = b;
    uhrHas[a] = true;
    uhrT[a] = esp_timer_get_time();
    portEXIT_CRITICAL(&mux);
    if (changed) LOGF("UHR 0F %02X -> %02X", a, b);
  } else {
    LOGF("UHR ?? %02X (ohne Abfrage)", b);
  }
}

static void rxTask(void *arg) {
  bool cpuSide = arg != nullptr;
  uart_port_t u = cpuSide ? U_CPU : U_UHR;
  QueueHandle_t q = cpuSide ? qCpu : qUhr;
  Parser parser;
  RxErrorMatcher rxErr;
  uint8_t d[64];
  uart_event_t ev;
  for (;;) {
    if (cpuSide) {
      hb = hb + 1;
      latencyCheck();
    }
    if (xQueueReceive(q, &ev, pdMS_TO_TICKS(cpuSide && latQEndUs ? 5 : 100)) != pdTRUE) continue;
    switch (ev.type) {
      case UART_DATA: {
        int n = uart_read_bytes(u, d, ev.size < sizeof(d) ? ev.size : sizeof(d), 0);
        // Byte mit Paritäts-/Rahmenfehler nicht verwenden: nicht beantworten, nicht weiterreichen, nicht merken
        uart_event_t nx;
        bool errNext = n > 0 && xQueuePeek(q, &nx, 0) == pdTRUE && (nx.type == UART_PARITY_ERR || nx.type == UART_FRAME_ERR);
        if (errNext) {
          xQueueReceive(q, &nx, 0);
          (cpuSide ? st.cpuErr : st.uhrErr)++;
          if (cpuSide) probeWatch(true);
        }
        if (n > 0 && rxErr.dropByte(esp_timer_get_time(), errNext)) {
          n--;
          st.badBytes++;
          if (n == 0) parser.n = parser.need = 0;
        }
        for (int i = 0; i < n; i++) cpuSide ? onCpuByte(d[i], parser) : onUhrByte(d[i]);
        break;
      }
      case UART_PARITY_ERR:
      case UART_FRAME_ERR:
        (cpuSide ? st.cpuErr : st.uhrErr)++;
        if (cpuSide) probeWatch(true);
        rxErr.onError(esp_timer_get_time());
        parser.n = parser.need = 0;
        break;
      case UART_FIFO_OVF:
      case UART_BUFFER_FULL:
        uart_flush_input(u);
        xQueueReset(q);
        break;
      default:
        break;   // UART_BREAK: 00 am Zyklusanfang ist ein normales Byte mit Parität 0
    }
  }
}

void init() {
  memset(uhrHas, 0, sizeof(uhrHas));
  memset(cpuHas, 0, sizeof(cpuHas));
  uartSetup(U_CPU, pin::CPU_TX, pin::CPU_RX, &qCpu);
  uartSetup(U_UHR, pin::UHR_TX, pin::UHR_RX, &qUhr);
  gpio_set_intr_type((gpio_num_t)pin::CPU_RX, GPIO_INTR_NEGEDGE);   // Startbits für die Antwortzeit
  gpio_isr_handler_add((gpio_num_t)pin::CPU_RX, bEdgeIsr, nullptr);
  // CPU-Seite mit höchster Priorität (Antwortfenster), beide auf Kern 1 (WLAN läuft auf Kern 0)
  xTaskCreatePinnedToCore(rxTask, "busCpu", 4096, (void *)1, configMAX_PRIORITIES - 1, nullptr, 1);
  xTaskCreatePinnedToCore(rxTask, "busUhr", 4096, nullptr, configMAX_PRIORITIES - 2, nullptr, 1);
}

void setActive(bool on) {
  if (on != isActive) LOGF("BUS %s", on ? "ESP antwortet" : "nur mitlesen");
  isActive = on;
}
bool active() { return isActive; }

bool uhrValue(uint8_t addr, uint8_t *v) {
  portENTER_CRITICAL(&mux);
  bool h = uhrHas[addr];
  *v = uhrVal[addr];
  portEXIT_CRITICAL(&mux);
  return h;
}

bool cpuValue(uint8_t elem, uint8_t *v) {
  portENTER_CRITICAL(&mux);
  bool h = cpuHas[elem];
  *v = cpuVal[elem];
  portEXIT_CRITICAL(&mux);
  return h;
}

static uint32_t ageMs(int64_t t) {
  int64_t d = (esp_timer_get_time() - t) / 1000;
  return d < 0 ? 0 : d >= UINT32_MAX ? UINT32_MAX - 1 : (uint32_t)d;
}

uint32_t uhrAgeMs(uint8_t addr) {
  portENTER_CRITICAL(&mux);
  bool h = uhrHas[addr];
  int64_t t = uhrT[addr];
  portEXIT_CRITICAL(&mux);
  return h ? ageMs(t) : UINT32_MAX;
}

void setUhr(uint8_t a, uint8_t v) {
  portENTER_CRITICAL(&mux);
  uhrVal[a] = v;
  uhrHas[a] = true;
  uhrT[a] = esp_timer_get_time();
  portEXIT_CRITICAL(&mux);
}
void sendUhr(const uint8_t *d, int n) {
  if (isActive) uart_write_bytes(U_UHR, (const char *)d, n);
}

bool cpuNewer(uint8_t addr) {
  portENTER_CRITICAL(&mux);
  bool r = cpuHas[addr] && (!uhrHas[addr] || cpuT[addr] >= uhrT[addr]);
  portEXIT_CRITICAL(&mux);
  return r;
}

uint32_t cpuAgeMs(uint8_t elem) {
  portENTER_CRITICAL(&mux);
  bool h = cpuHas[elem];
  int64_t t = cpuT[elem];
  portEXIT_CRITICAL(&mux);
  return h ? ageMs(t) : UINT32_MAX;
}

uint32_t msSinceCpuByte() { return ageMs(lastCpuByteUs); }
// Prüfimpuls ohne PWM-Störungen an IO48 (M10): während der ganzen Prüfung Relais mit 100 %
static Probe probeA3() {
  static portMUX_TYPE pm = portMUX_INITIALIZER_UNLOCKED;
  for (int k = 0; k < 3; k++) {
    // Ruhe an IO48 abwarten (≥ 1 ms ohne Flanke), damit ein Uhrbyte (über NC bei gezogenem JP1) nicht mitzählt
    int64_t t0 = esp_timer_get_time();
    uint32_t q0 = hw::echoEdges();
    while (esp_timer_get_time() - hw::lastEchoUs() < 1000) {
      if (esp_timer_get_time() - t0 > 30000) {
        st.probeFail[0]++;
        LOGF("PRUEFIMPULS Versuch %d: keine Ruhe an IO48 (30 ms, %lu Flanken)", k + 1, (unsigned long)(hw::echoEdges() - q0));
        return Probe::NoEcho;
      }
      vTaskDelay(1);
    }
    uint32_t cpuMs = msSinceCpuByte();
    if (cpuMs < 12) {
      st.probeFail[1]++;
      LOGF("PRUEFIMPULS Versuch %d: CPU-Abfrage begann (%lu ms)", k + 1, (unsigned long)cpuMs);
      return Probe::Busy;
    }
    uint32_t e0 = hw::echoEdges();
    probeUs = esp_timer_get_time();
    st.probes++;
    portENTER_CRITICAL(&pm);
    uart_set_line_inverse(U_CPU, UART_SIGNAL_INV_DISABLE);   // TX-Ruhe HIGH -> Transistor an -> A LOW
    esp_rom_delay_us(40);
    uart_set_line_inverse(U_CPU, UART_SIGNAL_TXD_INV);
    portEXIT_CRITICAL(&pm);
    esp_rom_delay_us(60);
    if (hw::echoEdges() == e0) {
      esp_rom_delay_us(500);   // nur für die Diagnose: kommt die Flanke verspätet?
      st.probeFail[2]++;
      LOGF("PRUEFIMPULS Versuch %d: kein Echo (nach 0,5 ms %lu Flanken, IO48=%d, CPU vor %lu ms)", k + 1,
           (unsigned long)(hw::echoEdges() - e0), gpio_get_level((gpio_num_t)pin::A_ECHO), (unsigned long)cpuMs);
      return Probe::NoEcho;
    }
    vTaskDelay(2);
  }
  return Probe::Ok;
}

Probe probeA() {
  hw::relayBoost(true);
  vTaskDelay(1);   // letzte PWM-Spitze abklingen lassen (die Ruhe-Erkennung wartet ohnehin ≥ 1 ms)
  Probe r = probeA3();
  hw::relayBoost(false);
  return r;
}

uint32_t answersSent() { return st.answers; }
uint32_t heartbeat() { return hb; }
Stats stats() { return st; }
}  // namespace bus
