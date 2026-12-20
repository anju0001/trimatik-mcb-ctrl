#include "rtc.h"
#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>
#include <sys/time.h>
#include "config.h"
#include "log.h"
#include "speicher.h"
#include "notice.h"
#include "prog.h"
#include "rtc_zeit.h"

namespace rtc {
static constexpr uint8_t ADDR = 0x68, REG_CTRL = 0x0E, REG_STATUS = 0x0F, OSF = 0x80;
static volatile State st = State::None;
static volatile bool synced = false;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;   // schützt in, tGelesen
static Info in = {};
static uint32_t tGelesen = 0;
static Preferences prefs;

static bool readRegs(uint8_t reg, uint8_t *d, int n) {
  Wire.beginTransmission(ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)ADDR, n) != n) return false;
  for (int i = 0; i < n; i++) d[i] = Wire.read();
  return true;
}
static bool writeRegs(uint8_t reg, const uint8_t *d, int n) {
  Wire.beginTransmission(ADDR);
  Wire.write(reg);
  Wire.write(d, n);
  return Wire.endTransmission() == 0;
}

static bool lies(int64_t *t) {
  uint8_t r[7];
  return readRegs(0x00, r, 7) && rtcz::decode(r, t);
}

// Abweichung zur Systemzeit: Der Chip liefert nur ganze Sekunden, darum am Sekundenwechsel ablesen (auf ≈ 10 ms genau)
static void messe() {
  int64_t a, b;
  if (!lies(&a)) return;
  for (int i = 0; i < 120; i++) {
    vTaskDelay(pdMS_TO_TICKS(10));
    if (!lies(&b)) return;
    if (b == a) continue;
    timeval tv;
    gettimeofday(&tv, nullptr);
    int64_t d = (b - tv.tv_sec) * 1000 - tv.tv_usec / 1000;
    if (d > INT32_MAX || d < -INT32_MAX) return;
    portENTER_CRITICAL(&mux);
    in.gemessen = true;
    in.abweichungMs = (int32_t)d;
    in.gemessenT = tv.tv_sec;
    portEXIT_CRITICAL(&mux);
    LOGF("RTC ging %ld ms %s", (long)(d < 0 ? -d : d), d < 0 ? "nach" : "vor");
    return;
  }
}

// Einmal je Start: Nur nach einem Einschalten sagt das Oszillator-Stopp-Flag etwas über die Batterie
static void pruefeBatterie(bool osf) {
  esp_reset_reason_t r = esp_reset_reason();
  if ((r != ESP_RST_POWERON && r != ESP_RST_BROWNOUT) || millis() > 30000) return;
  int64_t t = 0;
  if (!osf && !lies(&t)) return;
  portENTER_CRITICAL(&mux);
  in.batterie = osf ? Batterie::Leer : Batterie::Gehalten;
  in.batterieT = t;
  portEXIT_CRITICAL(&mux);
  speicher::uchar(prefs, "bat", (uint8_t)in.batterie);
  speicher::long64(prefs, "batT", t);
  if (osf) notice::add(notice::HINWEIS, "Batterie-Uhr (RTC): Batterie leer oder fehlt, die Uhrzeit ging beim Ausschalten verloren.");
}

static bool store() {
  uint8_t r[7], ctrl = 0x04, status;   // Oszillator läuft auch an der Batterie, kein Rechteckausgang
  timeval tv;
  gettimeofday(&tv, nullptr);
  vTaskDelay(pdMS_TO_TICKS((1000000 - tv.tv_usec) / 1000 + 2));   // Schreiben startet die Sekunde im Chip neu: knapp nach dem Sekundenwechsel
  rtcz::encode((int64_t)time(nullptr), r);
  if (!writeRegs(REG_CTRL, &ctrl, 1) || !writeRegs(0x00, r, 7) || !readRegs(REG_STATUS, &status, 1)) return false;
  status &= ~OSF;                      // erst nach dem Stellen: ab jetzt ist die Zeit gültig
  return writeRegs(REG_STATUS, &status, 1);
}

// Ein Durchgang; false = kein Zugriff
static bool step() {
  uint8_t status;
  if (!readRegs(REG_STATUS, &status, 1)) return false;
  bool first = st == State::None;
  if (first) LOGF("RTC DS3231 gefunden%s", status & OSF ? ", Zeit ungueltig (Batterie leer oder neu)" : "");
  if (first) pruefeBatterie(status & OSF);
  bool valid = !(status & OSF);
  if (!prog::timeValid() && valid) {
    uint8_t r[7];
    int64_t t;
    if (!readRegs(0x00, r, 7)) return false;
    valid = rtcz::decode(r, &t) && t > prog::TIME_MIN;
    if (valid && !prog::timeValid()) {   // NTP kann inzwischen schneller gewesen sein
      timeval tv = {(time_t)t, 0};
      settimeofday(&tv, nullptr);
      LOGF("RTC Uhrzeit uebernommen");
    }
  }
  if (prog::timeValid() && (synced || !valid)) {
    if (synced && valid) messe();
    synced = false;
    if (!store()) {
      synced = true;
      return false;
    }
    valid = true;
    LOGF("RTC gestellt");
  }
  int64_t t = 0;
  if (valid && !lies(&t)) return false;
  portENTER_CRITICAL(&mux);
  in.zeit = t;
  tGelesen = millis();
  portEXIT_CRITICAL(&mux);
  st = valid ? State::Ok : State::Invalid;
  return true;
}

static void task(void *) {
  prefs.begin("rtc", false);
  uint8_t bat = prefs.getUChar("bat", 0);
  portENTER_CRITICAL(&mux);
  in.batterie = bat <= 2 ? (Batterie)bat : Batterie::Ungeprueft;
  portEXIT_CRITICAL(&mux);
  int64_t batT = prefs.getLong64("batT", 0);
  portENTER_CRITICAL(&mux);
  in.batterieT = batT;
  portEXIT_CRITICAL(&mux);
  Wire.begin(pin::TP_SDA, pin::TP_SCL, 100000);
  Wire.setTimeOut(20);
  int fails = 0;
  for (;;) {
    if (step()) fails = 0;
    else if (st != State::None && ++fails >= 3) {
      st = State::None;
      LOGF("RTC antwortet nicht mehr");
    }
    vTaskDelay(pdMS_TO_TICKS(st == State::None ? 60000 : 10000));
  }
}

void init() { xTaskCreatePinnedToCore(task, "rtc", 4096, nullptr, 1, nullptr, 0); }
State state() { return st; }
Info info() {
  portENTER_CRITICAL(&mux);
  Info i = in;
  uint32_t t = tGelesen;
  portEXIT_CRITICAL(&mux);
  if (st != State::Ok) i.zeit = 0;
  if (i.zeit) i.zeit += (millis() - t) / 1000;   // höchstens 10 s alt, bis jetzt weitergezählt
  return i;
}
void timeSynced() { synced = true; }
}  // namespace rtc
