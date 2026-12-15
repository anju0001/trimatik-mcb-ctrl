// Hardware-Test X4-Board v2.3 – automatisch, gesteuert vom PC (hwtest.py). Ohne Regelung, ohne Netzteil PS1.
// Protokoll: eine Befehlszeile rein, genau eine Antwortzeile "@{json}" raus. Alles andere ist Rauschen (Boot-Log).
// Versorgung: USB am UART-Anschluss des DevKit ODER 5 V an JP1 Stift 1, nie beides. JP1 gebrückt.
#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include "config.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "soc/usb_serial_jtag_reg.h"
#include "soc/soc.h"

static constexpr const char *VERSION = "hwtest-2";
static constexpr uint8_t PWM_BITS = 10;
static constexpr uart_port_t U_CPU = UART_NUM_1, U_UHR = UART_NUM_2;

static bool kick = false;              // 595 zyklisch latchen = Watchdog U6 retriggern
static uint8_t pat[4] = {0, 0, 0, 0};  // b[0] = U2, b[1] = U3, b[2] = U4, b[3] = U5
static uint32_t kickT = 0, kicks = 0, rbErr = 0;
static uint8_t pwmPct = 0;             // aktuelles Tastverhältnis Relais
static uint8_t holdPct = cfgc::RELAY_HOLD_DEFAULT;
static volatile uint32_t echoCnt = 0;

// Koppelpunkte (Schaltplan v5.3): Byte/Bit in der Kette, Zeile, Spalte (X4-Pin)
struct Kp { uint8_t byte, bit, zeile, spalte; };
static const Kp KP[26] = {
  {0, 0, 11, 26}, {0, 1, 11, 25}, {0, 2, 11, 24}, {0, 3, 11, 23}, {0, 4, 11, 12}, {0, 5, 11, 13}, {0, 6, 11, 14}, {0, 7, 11, 15},
  {1, 0, 17, 26}, {1, 1, 17, 25}, {1, 2, 17, 24}, {1, 3, 17, 23}, {1, 4, 17, 12}, {1, 5, 17, 13}, {1, 6, 17, 14}, {1, 7, 17, 15},
  {2, 0, 22, 26}, {2, 1, 22, 25}, {2, 2, 22, 24}, {2, 3, 22, 23}, {2, 4, 22, 12}, {2, 5, 22, 13}, {2, 6, 22, 14}, {2, 7, 22, 15},
  {3, 1, 16, 13}, {3, 2, 16, 14},
};

static void IRAM_ATTR echoIsr() { echoCnt = echoCnt + 1; }

static void inputNoPull(int p) {
  gpio_config_t c = {};
  c.pin_bit_mask = 1ULL << p;
  c.mode = GPIO_MODE_INPUT;
  c.pull_up_en = GPIO_PULLUP_DISABLE;
  c.pull_down_en = GPIO_PULLDOWN_DISABLE;
  c.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&c);
}

static void uartPins(uart_port_t u, int tx, int rx) {
  uart_set_pin(u, tx, rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  gpio_set_pull_mode((gpio_num_t)rx, GPIO_FLOATING);
}

static void uartSetup(uart_port_t u, int tx, int rx) {
  uart_config_t c = {};
  c.baud_rate = 1200;
  c.data_bits = UART_DATA_8_BITS;
  c.parity = UART_PARITY_EVEN;
  c.stop_bits = UART_STOP_BITS_1;
  c.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  c.source_clk = UART_SCLK_DEFAULT;
  uart_driver_install(u, 256, 0, 0, nullptr, 0);
  uart_param_config(u, &c);
  uart_set_line_inverse(u, UART_SIGNAL_TXD_INV);   // Ruhe -> Transistor aus -> Leitung frei
  uartPins(u, tx, rx);
}

// ---------- 595 / Watchdog / Relais ----------
// Rücklesen prüfen: zurück = gesendet um 1 Bit nach links (MODE1-Abtastung), letztes Bit unbestimmt
static bool readbackOk(const uint8_t out[4], const uint8_t back[4]) {
  uint32_t o = (uint32_t)out[0] << 24 | out[1] << 16 | out[2] << 8 | out[3];
  uint32_t b = (uint32_t)back[0] << 24 | back[1] << 16 | back[2] << 8 | back[3];
  return ((o << 1) & ~1u) == (b & ~1u);
}

static bool latch595(uint8_t *backOut = nullptr) {
  uint8_t out[4] = {pat[3], pat[2], pat[1], pat[0]}, back[4];
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  SPI.transferBytes(out, back, 4);
  gpio_set_level((gpio_num_t)pin::RCLK, 1);
  delayMicroseconds(2);
  gpio_set_level((gpio_num_t)pin::RCLK, 0);
  SPI.endTransaction();
  // Rücklesen: QH' wechselt an der steigenden Flanke -> an der fallenden abtasten (MODE1). Damit kommt
  // eindeutig Bit 30..0 und als letztes das erste neu eingeschobene Bit (Wettlauf mit MOSI) -> LSB ignorieren.
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE1));
  SPI.transferBytes(out, back, 4);
  SPI.endTransaction();
  kicks++;
  if (backOut) memcpy(backOut, back, 4);
  bool ok = readbackOk(out, back);
  if (!ok) rbErr++;
  return ok;
}

static void pwm(uint8_t pct) {
  uint32_t max = (1u << PWM_BITS) - 1;
  ledcWrite(pin::RELAY, pct >= 100 ? max : max * pct / 100);
  pwmPct = pct;
}

static void service() {
  if (kick && millis() - kickT >= cfgc::KICK_MS) {
    kickT = millis();
    latch595();
  }
}
static void waitMs(uint32_t ms) {
  uint32_t t = millis();
  while (millis() - t < ms) { service(); delay(1); }
}
static void kickOn() {
  if (!kick) { kick = true; kickT = millis(); latch595(); waitMs(20); }
}
static void relayOn() { kickOn(); pwm(100); waitMs(cfgc::RELAY_PULLIN_MS); pwm(holdPct); }
static void relayOff() { pwm(0); }
static int rd(int p) { return gpio_get_level((gpio_num_t)p); }
static uint8_t cols() {   // Bit 0..3 = Spalte A X4-26..23, Bit 4..7 = Spalte B X4-12..15 (Platinenseite J2)
  uint8_t v = 0;
  for (int i = 0; i < 4; i++) v |= rd(pin::COL_A[i]) << i | rd(pin::COL_B[i]) << (i + 4);
  return v;
}
static uint8_t rows() {   // Bit 0..3 = Zeile 11, 16, 17, 22
  return rd(pin::ROW_Z11) | rd(pin::ROW_Z16) << 1 | rd(pin::ROW_Z17) << 2 | rd(pin::ROW_Z22) << 3;
}

// ---------- Ausgabe ----------
static String out;
static void begin() { out = "@{"; }
static void kv(const char *k, long v) { out += "\""; out += k; out += "\":"; out += v; out += ","; }
static void ks(const char *k, const String &v) { out += "\""; out += k; out += "\":\""; out += v; out += "\","; }
static void kraw(const char *k, const String &v) { out += "\""; out += k; out += "\":"; out += v; out += ","; }
static void end() {
  kv("kick", kick); kv("pwm", pwmPct); kv("rberr", rbErr);
  out.remove(out.length() - 1);
  out += "}";
  Serial.println(out);
}
static String hex8(const uint8_t *b) { char s[9]; snprintf(s, sizeof s, "%02X%02X%02X%02X", b[0], b[1], b[2], b[3]); return s; }

// ---------- Befehle ----------
static void cmdInfo() {
  esp_chip_info_t ci;
  esp_chip_info(&ci);
  uint32_t fl = 0;
  esp_flash_get_size(nullptr, &fl);
  begin();
  ks("ver", VERSION); kv("rev", ci.revision); kv("cores", ci.cores); kv("flash", fl); kv("psram", ESP.getPsramSize());
  ks("mac", WiFi.macAddress()); kv("reset", esp_reset_reason()); kv("up_ms", millis());
  end();
}

static void cmdLevels() {
  begin();
  kv("rows", rows()); kv("cols", cols()); kv("led_gn", rd(pin::LED_GN)); kv("led_rt", rd(pin::LED_RT));
  kv("io48", rd(pin::A_ECHO)); kv("io16", rd(pin::CPU_RX)); kv("io47", rd(pin::UHR_RX)); kv("echo", echoCnt);
  // Spannungen der Teiler-Eingänge mit ADC (nur ADC-fähige Pins), danach Pins wiederherstellen
  String mv = "{";
  const struct { const char *n; int p; } ad[] = {{"z16", pin::ROW_Z16}, {"z22", pin::ROW_Z22}, {"z11", pin::ROW_Z11},
    {"z17", pin::ROW_Z17}, {"a26", pin::COL_A[0]}, {"a25", pin::COL_A[1]}, {"b12", pin::COL_B[0]}, {"b13", pin::COL_B[1]},
    {"led_gn", pin::LED_GN}, {"led_rt", pin::LED_RT}, {"io16", pin::CPU_RX}};
  for (auto &a : ad) {
    mv += "\""; mv += a.n; mv += "\":"; mv += analogReadMilliVolts(a.p); mv += ",";
    inputNoPull(a.p);
  }
  uartPins(U_CPU, pin::CPU_TX, pin::CPU_RX);
  mv.remove(mv.length() - 1);
  mv += "}";
  kraw("mv", mv);
  end();
}

static void cmdReadback() {
  uint8_t save[4];
  memcpy(save, pat, 4);
  uint32_t e0 = rbErr;
  int n = 0;
  String first = "";
  auto one = [&]() {
    uint8_t back[4];
    if (!latch595(back) && !first.length()) { uint8_t o[4] = {pat[3], pat[2], pat[1], pat[0]}; first = hex8(o) + "/" + hex8(back); }
    n++;
  };
  const uint8_t fixed[][4] = {{0, 0, 0, 0}, {0xFF, 0xFF, 0xFF, 0xFF}, {0xA5, 0x5A, 0xA5, 0x5A}, {0x5A, 0xA5, 0x5A, 0xA5}};
  for (auto &f : fixed) { memcpy(pat, f, 4); one(); }
  for (int b = 0; b < 32; b++) { memset(pat, 0, 4); pat[b / 8] = 1 << (b % 8); one(); }
  memcpy(pat, save, 4);
  if (kick) latch595();
  begin(); kv("n", n); kv("err", rbErr - e0); ks("first", first); end();
}

static void cmdWatchdog() {   // Relais an, Kick stoppen, Zeit bis K5 abfällt (IO48 wieder HIGH über NC + R8)
  relayOn();
  waitMs(300);
  int before = rd(pin::A_ECHO);
  kick = false;
  uint32_t t0 = millis(), dt = 0;
  while (millis() - t0 < 2000) if (rd(pin::A_ECHO)) { dt = millis() - t0; break; }
  relayOff();
  begin(); kv("io48_on", before); kv("drop_ms", dt); end();
}

static bool k5In(uint32_t ms) { waitMs(ms); return rd(pin::A_ECHO) == 0; }

static void cmdSweep() {   // Halten: ab welchem % fällt K5 ab; Anzug: ab welchem % zieht K5 ohne 100-%-Impuls an
  kickOn();
  int holdMin = -1, pullMin = -1;
  for (int p = 100; p >= 5; p -= 5) {
    pwm(0); waitMs(150);
    pwm(100); waitMs(cfgc::RELAY_PULLIN_MS);
    pwm(p);
    if (k5In(500)) holdMin = p; else break;
  }
  pwm(0); waitMs(150);
  for (int p = 5; p <= 100; p += 5) {
    pwm(p);
    if (k5In(200)) { pullMin = p; break; }
    pwm(0); waitMs(100);
  }
  pwm(0);
  begin(); kv("hold_min", holdMin); kv("pull_min", pullMin); end();
}

static String loopOne(uart_port_t tx, uart_port_t rx, int &okOut, uint32_t &edges) {
  const uint8_t msg[] = {0x0F, 0x7F, 0x55, 0xAA, 0x00, 0xFF, 0x1F, 0x3A};
  uint8_t got[16];
  uart_flush_input(rx);
  uart_flush_input(tx);
  uint32_t e0 = echoCnt;
  uart_write_bytes(tx, (const char *)msg, sizeof msg);
  int n = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < 250 && n < (int)sizeof msg) {
    service();
    int r = uart_read_bytes(rx, got + n, sizeof msg - n, 5 / portTICK_PERIOD_MS);
    if (r > 0) n += r;
  }
  waitMs(20);
  edges = echoCnt - e0;
  okOut = n == (int)sizeof msg && memcmp(msg, got, n) == 0;
  String s;
  for (int i = 0; i < n; i++) { char h[3]; snprintf(h, 3, "%02X", got[i]); s += h; }
  return s;
}

static void cmdUart() {   // braucht J1-10 <-> J2-10 und J1-9 <-> J2-9 (Brücke oder 1:1-Kabel)
  relayOn();
  waitMs(200);
  int okA, okB;
  uint32_t eA, eB;
  String a = loopOne(U_CPU, U_UHR, okA, eA);
  String b = loopOne(U_UHR, U_CPU, okB, eB);
  begin(); kv("a_ok", okA); ks("a_rx", a); kv("a_echo", eA); kv("b_ok", okB); ks("b_rx", b); kv("b_echo", eB); end();
}

static void cmdMatrix() {   // je Koppelpunkt: nur dieses Bit setzen, Spalten der Platinenseite lesen (braucht Spaltenbrücken J1<->J2)
  relayOn();
  uint8_t save[4];
  memcpy(save, pat, 4);
  String r = "[";
  memset(pat, 0, 4); latch595(); waitMs(10);
  uint8_t off = cols();
  for (int i = 0; i < 26; i++) {
    memset(pat, 0, 4);
    pat[KP[i].byte] = 1 << KP[i].bit;
    latch595();
    waitMs(10);
    r += cols(); r += ",";
  }
  r.remove(r.length() - 1); r += "]";
  memset(pat, 0xFF, 4); latch595(); waitMs(10);
  uint8_t allOn = cols();
  relayOff(); waitMs(100);
  uint8_t relOff = cols();
  memcpy(pat, save, 4); latch595();
  begin(); kv("rows", rows()); kv("off", off); kv("all", allOn); kv("rel_off", relOff); kraw("kp", r); end();
}

static void cmdWifi() {
  WiFi.mode(WIFI_STA);
  int n = WiFi.scanNetworks();
  String s = "[";
  for (int i = 0; i < n && i < 8; i++) { s += "[\""; s += WiFi.SSID(i); s += "\","; s += WiFi.RSSI(i); s += "],"; }
  if (s.length() > 1) s.remove(s.length() - 1);
  s += "]";
  WiFi.scanDelete();
  WiFi.mode(WIFI_OFF);
  begin(); kv("n", n); kraw("nets", s); end();
}

static void dispatch(String line) {
  line.trim();
  if (!line.length()) return;
  int sp = line.indexOf(' ');
  String c = sp < 0 ? line : line.substring(0, sp);
  String a = sp < 0 ? "" : line.substring(sp + 1);
  a.trim();
  if (c == "info") cmdInfo();
  else if (c == "lv") cmdLevels();
  else if (c == "kick") { if (a.toInt()) kickOn(); else kick = false; begin(); end(); }
  else if (c == "relay") { if (a.toInt()) relayOn(); else relayOff(); begin(); end(); }
  else if (c == "hold") { holdPct = constrain(a.toInt(), 5, 100); if (pwmPct) pwm(holdPct); begin(); kv("hold", holdPct); end(); }
  else if (c == "pwm") { pwm(constrain(a.toInt(), 0, 100)); begin(); end(); }
  else if (c == "pat" && a.length() == 8) {
    for (int i = 0; i < 4; i++) pat[i] = strtoul(a.substring(2 * i, 2 * i + 2).c_str(), nullptr, 16);
    if (kick) latch595();
    begin(); ks("pat", hex8(pat)); end();
  }
  else if (c == "kp") {   // einen Koppelpunkt setzen (für Messung von Hand)
    int i = a.toInt();
    memset(pat, 0, 4);
    if (i >= 0 && i < 26) pat[KP[i].byte] = 1 << KP[i].bit;
    relayOn(); latch595();
    begin(); ks("pat", hex8(pat)); end();
  }
  else if (c == "rb") cmdReadback();
  else if (c == "wd") cmdWatchdog();
  else if (c == "sweep") cmdSweep();
  else if (c == "uart") cmdUart();
  else if (c == "mx") cmdMatrix();
  else if (c == "wifi") cmdWifi();
  else if (c == "gpiodump") {   // IDF-Ausgabe der Pinkonfiguration (Pull, Funktion, Eingang), landet im Log
    uint64_t m = 0;
    while (a.length()) {
      int sp2 = a.indexOf(' ');
      m |= 1ULL << (sp2 < 0 ? a : a.substring(0, sp2)).toInt();
      a = sp2 < 0 ? "" : a.substring(sp2 + 1);
    }
    Serial.flush();
    gpio_dump_io_configuration(stdout, m);
    fflush(stdout);
    begin(); end();
  }
  else if (c == "pull") {   // pull <pin> none|up|down, dann Pegel
    int sp2 = a.indexOf(' ');
    int p = a.substring(0, sp2).toInt();
    String m = a.substring(sp2 + 1);
    gpio_set_pull_mode((gpio_num_t)p, m == "up" ? GPIO_PULLUP_ONLY : m == "down" ? GPIO_PULLDOWN_ONLY : GPIO_FLOATING);
    delay(5);
    begin(); kv("pin", p); kv("level", rd(p)); end();
  }
  else if (c == "safe") { relayOff(); kick = false; memset(pat, 0, 4); begin(); end(); }
  else { begin(); ks("error", "unknown: " + line); end(); }
}

void setup() {
  CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_USB_PAD_ENABLE);   // IO19/20 als GPIO
  ledcAttach(pin::RELAY, cfgc::RELAY_PWM_HZ, PWM_BITS);
  ledcWrite(pin::RELAY, 0);
  pinMode(pin::RCLK, OUTPUT);
  digitalWrite(pin::RCLK, LOW);
  Serial.begin(115200);
  for (int p : {pin::ROW_Z16, pin::ROW_Z22, pin::ROW_Z11, pin::ROW_Z17, pin::LED_GN, pin::LED_RT, pin::A_ECHO, pin::ONEWIRE})
    inputNoPull(p);
  for (int i = 0; i < 4; i++) { inputNoPull(pin::COL_A[i]); inputNoPull(pin::COL_B[i]); }
  SPI.begin(pin::SCK, pin::SERBACK, pin::MOSI, -1);
  inputNoPull(pin::SERBACK);
  attachInterrupt(pin::A_ECHO, echoIsr, FALLING);
  uartSetup(U_CPU, pin::CPU_TX, pin::CPU_RX);
  uartSetup(U_UHR, pin::UHR_TX, pin::UHR_RX);
  WiFi.mode(WIFI_OFF);
  Serial.println("@{\"boot\":1}");
}

void loop() {
  service();
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') { dispatch(line); line = ""; }
    else if (line.length() < 80) line += c;
  }
  delay(1);
}
