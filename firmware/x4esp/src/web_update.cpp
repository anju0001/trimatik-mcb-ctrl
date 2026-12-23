#include "web_update.h"
#include <Preferences.h>
#include "esp_ota_ops.h"
#include "codier.h"
#include "control.h"
#include "freigabe.h"
#include "log.h"
#include "notice.h"
#include "update_key.h"
#include "update_kopf.h"
#include "version.h"

// Kennung für tools/signiere.py
extern const char X4FW_KENNUNG[];
const char X4FW_KENNUNG[] __attribute__((used)) = "X4FWVERSION=" FW_VERSION
#ifdef RELEASE
                                                    "\0X4FWART=release"
#endif
    ;

namespace update {
enum class Stand : uint8_t { Leer, Empfang, Bereit, Schreibt, Fehler };
static constexpr uint32_t VERGESSEN_MS = 15 * 60000UL, BLOCK = 4096;
static volatile Stand stand = Stand::Leer;
static updk::Kopf kopf = {};
static uint8_t roh[updk::LEN];
static uint8_t *bild = nullptr;
static volatile uint32_t empfangen = 0, geschrieben = 0, tLetzt = 0;   // empfangen: Byte der Datei einschließlich Kopf
static const char *volatile fehler = "";
static Preferences prefs;
static uint32_t zielOrt = 0;   // Partition dazu: Zwei Builds können dieselbe Versionsangabe haben
static String ziel;   // Version des letzten Updates, über dessen Ausgang noch nichts gemeldet ist

static void frei() {
  free(bild);
  bild = nullptr;
  empfangen = 0;
  geschrieben = 0;
}
static String scheitere(const char *f) {
  frei();
  fehler = f;
  stand = Stand::Fehler;
  LOGF("UPDATE abgelehnt: %s", f);
  return f;
}

void init() {
  LOGF("%s", X4FW_KENNUNG);   // der Verweis hält die Kennung in der Datei
  prefs.begin("update", false);
  ziel = prefs.getString("ziel", "");
  zielOrt = prefs.getUInt("ort", 0);
}
void tick() {
  if (ziel.length() && !freigabe::offen()) {
    if (zielOrt == esp_ota_get_running_partition()->address) notice::add(notice::HINWEIS, "Update geglueckt: Version %s laeuft.", FW_VERSION);
    else notice::add(notice::FEHLER, "Update auf %s fehlgeschlagen oder nicht bestaetigt. Es laeuft wieder %s.", ziel.c_str(), FW_VERSION);
    ziel = "";
    prefs.remove("ziel");
  }
}

bool lege(uint32_t offset, uint32_t pos, const uint8_t *d, size_t n) {
  uint64_t ab = (uint64_t)offset + pos;
  if (stand == Stand::Schreibt) return false;
  if (offset == 0) {
    if (ab + n > updk::LEN) return false;
    memcpy(roh + ab, d, n);
    return true;
  }
  if (stand != Stand::Empfang || offset != empfangen || ab + n > (uint64_t)updk::LEN + kopf.groesse) return false;
  memcpy(bild + (ab - updk::LEN), d, n);
  tLetzt = millis();
  return true;
}

String uebernimm(uint32_t offset, uint32_t n) {
  if (stand == Stand::Schreibt) return "Das Update wird gerade installiert";
  if (offset == 0) {
    if (freigabe::offen()) return "Die laufende Version ist noch auf Probe: bitte erst die Probezeit abwarten";
    if (n != updk::LEN) return "Das ist keine Update-Datei";
    frei();
    const char *f = updk::lies(roh, UPDATE_KEY_A, UPDATE_KEY_B, sizeof(UPDATE_KEY_A), &kopf);
    if (*f) return scheitere(f);
    const esp_partition_t *p = esp_ota_get_next_update_partition(nullptr);
    if (!p || p->size < kopf.groesse) return scheitere("Kein Platz fuer die neue Firmware");
    bild = (uint8_t *)ps_malloc(kopf.groesse);
    if (!bild) return scheitere("Zu wenig Speicher");
    fehler = "";
    empfangen = updk::LEN;
    tLetzt = millis();
    stand = Stand::Empfang;
    LOGF("UPDATE Datei %s, %lu Byte", kopf.version, (unsigned long)kopf.groesse);
    return "";
  }
  if (stand != Stand::Empfang) return "Uebertragung bitte neu beginnen";
  if (offset != empfangen) return "";   // Wiederholung: Die Seite macht an der gemeldeten Stelle weiter
  empfangen = offset + n;
  tLetzt = millis();
  if (empfangen < updk::LEN + kopf.groesse) return "";
  uint8_t h[32];
  if (mbedtls_sha256(bild, kopf.groesse, h, 0) != 0 || memcmp(h, kopf.sha, 32)) return scheitere("Die Datei ist beschaedigt (Pruefsumme)");
  stand = Stand::Bereit;
  LOGF("UPDATE Datei vollstaendig und geprueft");
  return "";
}

static const char *schreibe() {
  const esp_partition_t *p = esp_ota_get_next_update_partition(nullptr);
  esp_ota_handle_t h;
  if (!p || esp_ota_begin(p, OTA_WITH_SEQUENTIAL_WRITES, &h) != ESP_OK) return "Schreiben laesst sich nicht beginnen";
  // Aus dem PSRAM schriebe der Treiber in Häppchen zu 32 Byte, jedes mit eigener Sperre beider Kerne: über internen Speicher gehen
  uint8_t *puffer = (uint8_t *)heap_caps_malloc(BLOCK, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  for (uint32_t i = 0; i < kopf.groesse; i += BLOCK) {
    uint32_t n = min(BLOCK, kopf.groesse - i);
    if (puffer) memcpy(puffer, bild + i, n);
    if (esp_ota_write(h, puffer ? puffer : bild + i, n) != ESP_OK) {
      esp_ota_abort(h);
      free(puffer);
      return "Fehler beim Schreiben";
    }
    geschrieben = min(i + BLOCK, kopf.groesse);
    vTaskDelay(1);
  }
  free(puffer);
  if (esp_ota_end(h) != ESP_OK) return "Die geschriebene Firmware ist fehlerhaft";   // prüft auch Chip und Prüfsumme
  prefs.putUInt("ort", p->address);
  prefs.putString("ziel", kopf.version);
  if (esp_ota_set_boot_partition(p) != ESP_OK) {
    prefs.remove("ziel");
    return "Umschalten auf die neue Version nicht moeglich";
  }
  return "";
}
static void task(void *) {
  control::forceBypass("Update");
  vTaskDelay(pdMS_TO_TICKS(1500));   // Relais ab, Antwort an den Browser hinaus
  const char *f = schreibe();
  if (!*f) {
    LOGF("UPDATE geschrieben, Neustart");
    vTaskDelay(pdMS_TO_TICKS(500));
    freigabe::neustart();
  }
  notice::add(notice::FEHLER, "Update nicht installiert: %s. Es laeuft weiter %s.", f, FW_VERSION);
  frei();
  fehler = f;
  stand = Stand::Fehler;
  control::holdBypass(control::UPDATE, false);
  vTaskDelete(nullptr);
}
String installiere() {
  if (freigabe::offen()) return "Die laufende Version ist noch auf Probe: bitte erst die Probezeit abwarten";
  if (stand != Stand::Bereit) return "Es liegt keine gepruefte Datei bereit";
  if (codier::busy()) return "Es wird gerade eine Codierung geschrieben, bitte danach noch einmal";
  stand = Stand::Schreibt;
  geschrieben = 0;
  control::holdBypass(control::UPDATE, true);
  if (xTaskCreatePinnedToCore(task, "update", 6144, nullptr, 1, nullptr, 0) != pdPASS) {
    stand = Stand::Bereit;
    control::holdBypass(control::UPDATE, false);
    return "Zu wenig Speicher";
  }
  return "";
}
void verwerfe() {
  if (stand == Stand::Schreibt) return;
  frei();
  fehler = "";
  stand = Stand::Leer;
}
bool laeuft() { return stand == Stand::Schreibt; }

String json() {
  if ((stand == Stand::Empfang || stand == Stand::Bereit) && millis() - tLetzt > VERGESSEN_MS) verwerfe();
  static const char *S[] = {"leer", "empfang", "bereit", "schreibt", "fehler"};
  bool da = stand == Stand::Empfang || stand == Stand::Bereit || stand == Stand::Schreibt;
  return String("{\"stand\":\"") + S[(int)stand] + "\",\"version\":\"" + (da ? kopf.version : "") + "\",\"groesse\":" + String(da ? kopf.groesse + updk::LEN : 0) +
         ",\"empfangen\":" + String(empfangen) + ",\"geschrieben\":" + String(geschrieben) + ",\"fehler\":\"" + fehler + "\",\"laufend\":\"" FW_VERSION "\",\"probe\":" +
         (freigabe::offen() ? "true" : "false") + ",\"probe_rest_s\":" + String(freigabe::restS()) + "}";
}
}  // namespace update
