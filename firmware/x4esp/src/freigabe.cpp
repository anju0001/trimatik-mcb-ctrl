#include "freigabe.h"
#include <Arduino.h>
#include "esp_ota_ops.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "control.h"
#include "log.h"
#include "speicher.h"

// Überschreibt die schwache Funktion des Arduino-Core (C-Bindung!): sonst gäbe er jede neue Version schon vor setup() frei
extern "C" bool verifyRollbackLater() { return true; }

namespace freigabe {
static constexpr uint32_t FRUEHESTENS_MS = 3 * 60000UL, FRIST_MS = 12 * 60000UL;
static volatile bool wartet = false, gesehen = false;

static esp_timer_handle_t notausstieg() {
  esp_timer_handle_t h = nullptr;
  esp_timer_create_args_t a = {};
  a.callback = [](void *) { esp_rom_software_reset_system(); };
  a.name = "rueckfall";
  if (esp_timer_create(&a, &h) == ESP_OK) esp_timer_start_once(h, 10000000);
  return h;
}
void neustart() {
  notausstieg();
  speicher::leeren();
  esp_restart();
}

static void zurueck() {
  LOGF("UPDATE nicht bestaetigt: zurueck zur alten Version");
  esp_timer_handle_t h = notausstieg();   // der Bootloader verwirft eine unbestätigte Version auch bei erzwungenem Neustart
  esp_ota_mark_app_invalid_rollback_and_reboot();   // kehrt nur zurück, wenn es keine alte Version gibt
  esp_timer_stop(h);
  LOGF("UPDATE Rueckfall nicht moeglich");
  esp_ota_mark_app_valid_cancel_rollback();
}

// Keine Sperren und keine WLAN-Aufrufe: muss auch laufen, wenn dort etwas hängt
static void task(void *) {
  while (wartet) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    if (gesehen) {
      esp_err_t e = esp_ota_mark_app_valid_cancel_rollback();
      LOGF("UPDATE freigegeben (%d)", (int)e);
      if (e == ESP_OK) break;
    }
    if (millis() > FRIST_MS) {
      zurueck();
      break;
    }
  }
  wartet = false;
  control::holdBypass(control::PROBEZEIT, false);
  vTaskDelete(nullptr);
}

void init() {
  esp_ota_img_states_t st;
  // NEW: Bootloader ohne Rückfall. Dann rettet wenigstens die Frist.
  wartet = esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK && (st == ESP_OTA_IMG_PENDING_VERIFY || st == ESP_OTA_IMG_NEW);
  if (!wartet) return;
  LOGF("UPDATE auf Probe (Zustand %d): Webseite zwischen 3 und 12 min nach dem Start oeffnen, sonst Rueckfall", (int)st);
  control::holdBypass(control::PROBEZEIT, true);
  xTaskCreatePinnedToCore(task, "freigabe", 4096, nullptr, 2, nullptr, 0);
}
void anfrage() {
  if (millis() > FRUEHESTENS_MS) gesehen = true;
}
bool offen() { return wartet; }
uint32_t restS() { return wartet && millis() < FRIST_MS ? (FRIST_MS - millis()) / 1000 : 0; }
}  // namespace freigabe
