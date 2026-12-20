#include "temp.h"
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Preferences.h>
#include "config.h"
#include "log.h"
#include "speicher.h"

namespace temp {
static OneWire ow(pin::ONEWIRE);
static DallasTemperature dt(&ow);
static Preferences prefs;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static Sensor sens[MAX];
static DeviceAddress addr[MAX];
static int count = 0;
static char roleRom[2][17];   // 0 vorlauf, 1 ruecklauf
static const char *ROLES[2] = {"vorlauf", "ruecklauf"};

static void romHex(const DeviceAddress a, char *out) {
  for (int i = 0; i < 8; i++) sprintf(out + 2 * i, "%02X", a[i]);
  out[16] = 0;
}

static const char *roleOf(const char *rom) {
  for (int r = 0; r < 2; r++)
    if (roleRom[r][0] && !strcasecmp(roleRom[r], rom)) return ROLES[r];
  return "";
}

// Sucht die Fühler am Bus. Liste nur ersetzen, wenn sich etwas geändert hat; Messwerte bekannter Fühler bleiben stehen.
static int find(DeviceAddress *out) {
  dt.begin();
  int n = dt.getDeviceCount(), found = 0;
  for (int i = 0; i < n && found < MAX; i++)
    if (dt.getAddress(out[found], i)) found++;
  return found;
}

static void scan(bool first) {
  DeviceAddress neu[MAX];
  int n = find(neu);
  auto known = [&](const DeviceAddress a, const DeviceAddress *l, int m) {
    for (int i = 0; i < m; i++)
      if (memcmp(a, l[i], 8) == 0) return true;
    return false;
  };
  auto missing = [&]() {
    for (int i = 0; i < count; i++)
      if (!known(addr[i], neu, n)) return true;
    return false;
  };
  if (!first && missing()) {   // Aussetzer? Erst ein zweiter Fehlschlag zählt
    vTaskDelay(pdMS_TO_TICKS(200));
    n = find(neu);
  }
  if (!first && n == count && !missing()) return;
  Sensor s[MAX] = {};
  for (int i = 0; i < n; i++) {
    romHex(neu[i], s[i].rom);
    s[i].c = NAN;
    for (int k = 0; k < count; k++)
      if (memcmp(neu[i], addr[k], 8) == 0) s[i] = sens[k];
  }
  portENTER_CRITICAL(&mux);
  for (int i = 0; i < n; i++) s[i].role = roleOf(s[i].rom);
  memcpy(sens, s, sizeof(Sensor) * n);
  memcpy(addr, neu, sizeof(DeviceAddress) * n);
  count = n;
  portEXIT_CRITICAL(&mux);
  LOGF("TEMP %d DS18B20 gefunden", n);
  for (int i = 0; i < n; i++) LOGF("TEMP Fuehler %s %s", s[i].rom, s[i].role);
  dt.setResolution(12);
  dt.setWaitForConversion(false);
}

static void task(void *) {
  dt.setAutoSaveScratchPad(false);   // nie ins EEPROM der Fühler schreiben
  scan(true);
  for (int round = 1;; round++) {    // Runde ≈ 10 s
    bool anyBad = false;
    if (count) {
      dt.requestTemperatures();
      vTaskDelay(pdMS_TO_TICKS(800));
    }
    for (int i = 0; i < count; i++) {
      float c = dt.getTempC(addr[i]);
      bool bad = c == DEVICE_DISCONNECTED_C || (c == 85.0f && !(fabsf(sens[i].c - c) < 10));   // 85 °C = Startwert ohne Wandlung, außer es war schon so warm
      anyBad |= bad;
      portENTER_CRITICAL(&mux);
      if (bad) sens[i].errors++;
      sens[i].c = bad ? NAN : c;
      portEXIT_CRITICAL(&mux);
    }
    vTaskDelay(pdMS_TO_TICKS(count ? 9200 : 10000));
    // Tausch im Betrieb: jede Minute suchen, bei Lesefehlern oder ohne Fühler gleich
    if (anyBad || count == 0 || round % 6 == 0) scan(false);
  }
}

void init() {
  prefs.begin("temp", false);
  for (int r = 0; r < 2; r++) strlcpy(roleRom[r], prefs.getString(ROLES[r], "").c_str(), sizeof(roleRom[r]));
  xTaskCreatePinnedToCore(task, "temp", 4096, nullptr, 1, nullptr, 0);
}

int list(Sensor *out) {
  portENTER_CRITICAL(&mux);
  int n = count;
  memcpy(out, sens, sizeof(Sensor) * n);
  portEXIT_CRITICAL(&mux);
  return n;
}

bool assign(const char *role, const String &rom) {
  int r = -1;
  for (int i = 0; i < 2; i++)
    if (!strcmp(role, ROLES[i])) r = i;
  if (r < 0 || (rom.length() && rom.length() != 16)) return false;
  String neu = rom;
  neu.toUpperCase();
  speicher::text(prefs, ROLES[r], neu.c_str());
  portENTER_CRITICAL(&mux);
  strlcpy(roleRom[r], neu.c_str(), sizeof(roleRom[r]));
  for (int i = 0; i < count; i++) sens[i].role = roleOf(sens[i].rom);
  portEXIT_CRITICAL(&mux);
  LOGF("TEMP %s = %s", role, neu.length() ? neu.c_str() : "(keiner)");
  return true;
}

bool value(const char *role, float *c) {
  bool ok = false;
  portENTER_CRITICAL(&mux);
  for (int i = 0; i < count; i++)
    if (!strcmp(sens[i].role, role) && !isnan(sens[i].c)) {
      *c = sens[i].c;
      ok = true;
    }
  portEXIT_CRITICAL(&mux);
  return ok;
}
}  // namespace temp
