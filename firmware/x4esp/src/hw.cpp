#include "hw.h"
#include <SPI.h>
#include "config.h"
#include "driver/gpio.h"
#include "soc/usb_serial_jtag_reg.h"
#include "soc/soc.h"
#include "esp_timer.h"

namespace hw {
static SemaphoreHandle_t spiMtx;
static volatile uint32_t echoCnt = 0;
static volatile int64_t echoUs = 0, echoFirstUs = 0;
static volatile bool echoArmed = false;
static bool relayOnState = false, pullIn = false;
static uint32_t relayT0 = 0;
static uint8_t holdPct = cfgc::RELAY_HOLD_DEFAULT;
static constexpr uint8_t PWM_BITS = 10;

static void IRAM_ATTR echoIsr(void *) {
  echoCnt = echoCnt + 1;
  echoUs = esp_timer_get_time();
  if (echoArmed) {
    echoFirstUs = echoUs;
    echoArmed = false;
  }
}

static void inputNoPull(int p) {
  gpio_config_t c = {};
  c.pin_bit_mask = 1ULL << p;
  c.mode = GPIO_MODE_INPUT;
  c.pull_up_en = GPIO_PULLUP_DISABLE;       // alle Eingänge hängen an Teilern 100k/200k: kein interner Pull
  c.pull_down_en = GPIO_PULLDOWN_DISABLE;
  c.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&c);
}

void init() {
  // IO19/20 sind normale GPIOs (Rücklesen, 1-Wire): USB-PHY vom Pad trennen. Nativen USB-Port nie stecken.
  CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_USB_PAD_ENABLE);

  // Relais zuerst sicher aus (R2 hält Q1 ohnehin aus)
  ledcAttach(pin::RELAY, cfgc::RELAY_PWM_HZ, PWM_BITS);
  ledcWrite(pin::RELAY, 0);

  for (int p : {pin::ROW_Z16, pin::ROW_Z22, pin::ROW_Z11, pin::ROW_Z17, pin::LED_GN, pin::LED_RT, pin::A_ECHO}) inputNoPull(p);
  for (int i = 0; i < 4; i++) {
    inputNoPull(pin::COL_A[i]);
    inputNoPull(pin::COL_B[i]);
  }

  // RCLK: LOW halten (R9), erst steigende Flanke latcht + startet den Watchdog
  pinMode(pin::RCLK, OUTPUT);
  digitalWrite(pin::RCLK, LOW);
  spiMtx = xSemaphoreCreateMutex();
  SPI.begin(pin::SCK, pin::SERBACK, pin::MOSI, -1);
  inputNoPull(pin::SERBACK);   // R78 1 kΩ von QH' treibt; nach SPI.begin Pull wieder aus
  // TODO Prototyp: Treiberstärke IO11/12 klein (gpio_set_drive_capability ... GPIO_DRIVE_CAP_0), Signal am Oszi prüfen

  gpio_set_intr_type((gpio_num_t)pin::A_ECHO, GPIO_INTR_NEGEDGE);
  gpio_install_isr_service(ESP_INTR_FLAG_IRAM);   // ggf. schon installiert -> Fehler harmlos
  gpio_isr_handler_add((gpio_num_t)pin::A_ECHO, echoIsr, nullptr);
}

void spiLock() { xSemaphoreTake(spiMtx, portMAX_DELAY); }
void spiUnlock() { xSemaphoreGive(spiMtx); }

bool latch595(const uint8_t b[4]) {
  // Kette U2 -> U3 -> U4 -> U5: das zuerst gesendete Byte landet in U5; MSB zuerst -> Qn = Bit n
  uint8_t out[4] = {b[3], b[2], b[1], b[0]};
  uint8_t back[4];
  spiLock();
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  SPI.transferBytes(out, back, 4);
  gpio_set_level((gpio_num_t)pin::RCLK, 1);   // steigende Flanke: Latch + Watchdog-Retrigger
  delayMicroseconds(2);
  gpio_set_level((gpio_num_t)pin::RCLK, 0);
  // Dieselben Bytes noch einmal durchschieben: an QH' kommt der eben gelatchte Inhalt heraus,
  // danach steht er wieder im Schieberegister (nicht gelatcht, ändert die Ausgänge nicht).
  SPI.transferBytes(out, back, 4);
  SPI.endTransaction();
  spiUnlock();
  // TODO Prototyp: Bitlage am Oszi bestätigen (QH' ändert sich mit derselben Flanke, an der SPI abtastet)
  return memcmp(out, back, 4) == 0;
}

static void pwmPercent(uint8_t pct) {
  uint32_t max = (1u << PWM_BITS) - 1;   // ledcWrite(max) = voll an (Arduino-Core setzt dann 100 %)
  ledcWrite(pin::RELAY, pct >= 100 ? max : (max * pct) / 100);
}

void relayOn() {
  pwmPercent(100);
  relayOnState = true;
  pullIn = true;
  relayT0 = millis();
}

void relayOff() {
  ledcWrite(pin::RELAY, 0);
  relayOnState = false;
  pullIn = false;
}

void relayTick() {
  if (relayOnState && pullIn && millis() - relayT0 >= cfgc::RELAY_PULLIN_MS) {
    pullIn = false;
    pwmPercent(holdPct);
  }
}

bool relayIsOn() { return relayOnState; }

void setRelayHold(uint8_t percent) {
  if (percent < 20) percent = 20;   // darunter sicher kein Halten mehr
  if (percent > 100) percent = 100;
  holdPct = percent;
  if (relayOnState && !pullIn) pwmPercent(holdPct);
}

uint8_t relayHold() { return holdPct; }
uint32_t echoEdges() { return echoCnt; }
int64_t lastEchoUs() { return echoUs; }
void armEcho() {
  echoFirstUs = 0;
  echoArmed = true;
}
int64_t firstEchoUs() { return echoFirstUs; }
bool ledGreen() { return gpio_get_level((gpio_num_t)pin::LED_GN); }
bool ledRed() { return gpio_get_level((gpio_num_t)pin::LED_RT); }
}  // namespace hw
