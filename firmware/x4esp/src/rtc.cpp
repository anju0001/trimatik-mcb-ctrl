#include "rtc.h"
#include <Arduino.h>
#include <Wire.h>
#include <sys/time.h>
#include "config.h"
#include "log.h"
#include "prog.h"
#include "rtc_zeit.h"

namespace rtc {
static constexpr uint8_t ADDR = 0x68, REG_CTRL = 0x0E, REG_STATUS = 0x0F, OSF = 0x80;
static volatile State st = State::None;
static volatile bool synced = false;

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

static bool store() {
  uint8_t r[7], ctrl = 0x04, status;   // Oszillator läuft auch an der Batterie, kein Rechteckausgang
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
    synced = false;
    if (!store()) {
      synced = true;
      return false;
    }
    valid = true;
    LOGF("RTC gestellt");
  }
  st = valid ? State::Ok : State::Invalid;
  return true;
}

static void task(void *) {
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
void timeSynced() { synced = true; }
}  // namespace rtc
