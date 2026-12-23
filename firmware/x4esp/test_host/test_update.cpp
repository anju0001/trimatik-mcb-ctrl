// src/web_update.cpp mit einer echt signierten Datei: run_update.sh
#include <cassert>
#include <fstream>
#include <functional>
#include <iterator>
#include "Arduino.h"
static std::function<void()> auftrag;
#define pdMS_TO_TICKS(x) (x)
#define pdPASS 1
#define ps_malloc malloc
static void vTaskDelay(int) {}
static void vTaskDelete(void *) {}
struct Neustart {};
#define MALLOC_CAP_INTERNAL 0
#define MALLOC_CAP_8BIT 0
#define heap_caps_malloc(n, c) malloc(n)
static int xTaskCreatePinnedToCore(void (*f)(void *), const char *, int, void *, int, void *, int) { auftrag = [f] { f(nullptr); }; return pdPASS; }
static uint32_t min(uint32_t a, uint32_t b) { return a < b ? a : b; }
#include "../src/web_update.cpp"
uint32_t T = 1000;
int sperre = 0, otaFehlerBei = 0;
bool umgeschaltet = false;
static bool probe = false, halt = false;
static std::string meldung;
esp_partition_t slot = {0x640000, 0x650000};
std::string flash;
std::map<std::string, std::string> nvs;
void lauf(uint32_t) {}
void logbuf::printf(const char *, ...) {}
void notice::add(Level, const char *f, ...) { meldung = f; }
void control::holdBypass(Halter wer, bool an) { if (wer == UPDATE) halt = an; }
void freigabe::neustart() { throw Neustart(); }
static bool codiert = false;
bool codier::busy() { return codiert; }
esp_partition_t laeuft = {0x640000, 0x10000};
void control::forceBypass(const char *) {}
bool freigabe::offen() { return probe; }
uint32_t freigabe::restS() { return 0; }
#define CHECK(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n   %s\n", __LINE__, #x, update::json().c_str()); exit(1); } } while (0)
static std::string d;
static bool hat(const char *t) { return update::json().find(t) != std::string::npos; }
static String stueck(uint32_t ab, uint32_t n, const std::string &q) {
  for (uint32_t i = 0; i < n; i += 1436)
    if (!update::lege(ab, i, (const uint8_t *)q.data() + ab + i, min(1436, n - i))) return "abgelehnt";
  return update::uebernimm(ab, n);
}
static void alles(const std::string &q) {
  CHECK(stueck(0, 256, q) == "");
  for (uint32_t ab = 256; ab < q.size(); ab += 32768) CHECK(stueck(ab, min(32768, q.size() - ab), q) == "" || ab + 32768 >= q.size());
}
int main(int, char **a) {
  std::ifstream f(a[1], std::ios::binary), g(a[2], std::ios::binary);
  d.assign(std::istreambuf_iterator<char>(f), {});
  std::string fremd((std::istreambuf_iterator<char>(g)), {});
  update::init();
  CHECK(update::installiere() != "" && hat("leer"));
  CHECK(stueck(0, 256, fremd).find("Signatur") != std::string::npos);                        // mit fremdem Schlüssel signiert
  for (int i : {0, 8, 9, 12, 20, 59, 60, 91, 95, 120}) { std::string x = d; x[i] ^= 1; CHECK(stueck(0, 256, x) != "" && hat("fehler")); }
  { std::string x = d; x[92] = 0; CHECK(stueck(0, 256, x) != ""); x[92] = (char)255; CHECK(stueck(0, 256, x) != ""); }
  CHECK(stueck(0, 200, d) != "");
  CHECK(stueck(256, 100, d) == "abgelehnt");                                                  // Daten ohne gültigen Kopf
  probe = true; CHECK(stueck(0, 256, d) != ""); probe = false;                                // laufende Version noch auf Probe
  CHECK(stueck(0, 256, d) == "" && hat("\"empfangen\":256"));
  CHECK(update::installiere() != "");
  CHECK(stueck(256, 32768, d) == "" && hat("\"empfangen\":33024"));
  CHECK(!update::lege(256, 0, (const uint8_t *)d.data(), 10) && update::uebernimm(256, 32768) == "" && hat("\"empfangen\":33024"));   // Wiederholung nach verlorener Antwort
  CHECK(!update::lege(99999, 0, (const uint8_t *)d.data(), 10) && !update::lege(33024, d.size(), (const uint8_t *)d.data(), 10) && !update::lege(33024, 0xFFFFFFF0u, (const uint8_t *)d.data(), 100));
  { std::string x = d; x[d.size() / 2] ^= 1; alles(x); CHECK(hat("fehler") && hat("Pruefsumme") && update::installiere() != ""); }
  alles(d); CHECK(hat("bereit") && hat(FW_VERSION));
  update::verwerfe(); CHECK(hat("leer") && update::installiere() != "");
  alles(d); T += 16 * 60000; CHECK(hat("leer"));                                              // vergessene Datei
  alles(d); otaFehlerBei = 5; CHECK(update::installiere() == "" && update::laeuft() && stueck(0, 256, d) != ""); auftrag(); CHECK(hat("Fehler beim Schreiben") && !umgeschaltet && !halt && meldung.find("nicht installiert") == 7 && nvs["ziel"].empty());
  alles(d); codiert = true; CHECK(update::installiere() != "" && hat("bereit") && !halt); codiert = false;
  CHECK(update::installiere() == "" && halt && update::installiere() != "");
  bool neu = false;
  try { auftrag(); } catch (Neustart) { neu = true; }
  CHECK(neu && umgeschaltet && halt && flash == d.substr(256) && !nvs["ziel"].empty());
  // nach dem Neustart läuft die andere Partition, bei einem Rückfall wieder die alte (mit derselben Versionsangabe)
  auto vorher = nvs; laeuft.address = slot.address;
  meldung = ""; update::init(); probe = true; update::tick(); CHECK(meldung == ""); probe = false; update::tick(); CHECK(meldung.find("geglueckt") != std::string::npos && nvs["ziel"].empty());
  nvs = vorher; laeuft.address = 0x10000; update::init(); update::tick(); CHECK(meldung.find("fehlgeschlagen") != std::string::npos);
  puts("Update-Test ok");
}
