// src/speicher.cpp am nachgebildeten Bus (Zyklus aus uno/bus_emu/emu_log.txt): run_speicher.sh
#include <stdlib.h>
#include <map>
#include <new>
#include <string>
#include <vector>
#include "Arduino.h"
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) (void)(x)
#define portEXIT_CRITICAL(x) (void)(x)
static bool keinSpeicher = false;
static void *hole(size_t n) { return keinSpeicher ? nullptr : malloc(n); }
#include <Preferences.h>
std::map<std::string, std::string> nvs;
#define malloc hole
#include "../src/speicher.cpp"
#undef malloc
uint32_t T = 0xFFFFF000u;   // über den Überlauf von millis() hinweg
int sperre = 0;
void lauf(uint32_t) {}
static std::vector<std::string> meldungen;
void notice::add(Level, const char *t, ...) { meldungen.push_back(t); }
void logbuf::printf(const char *, ...) {}
static control::Mode md = control::Mode::Active;
control::Mode control::mode() { return md; }
static const int BYTES[] = {0, 35, 45, 79, 90, 121, 133, 143, 165, 176, 187, 208, 220, 230};
static bool aus = false, dauernd = false;
static uint32_t bus0 = 0xFFFFF000u, stille = 0;
uint32_t bus::msSinceCpuByte() {
  if (dauernd) return 9;
  if (aus) return T - stille;
  uint32_t p = (T - bus0) % 1700, r = 0;
  for (int b : BYTES) if ((uint32_t)b <= p) r = p - b;
  return r;
}
#define CHECK(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static Preferences a, b;
static uint32_t laufe(uint32_t ms) {   // prüft, dass nur in der langen Pause geschrieben wird; Rückgabe = Zeit bis alles geschrieben war
  uint32_t t0 = T, fertig = 0;
  for (; T - t0 < ms; T += 20) {
    auto vor = nvs;
    speicher::tick();
    if (vor != nvs) {
      fertig = T - t0;
      if (!aus && !dauernd) { uint32_t p = (T - bus0) % 1700; CHECK(p >= 330 && p <= 730); }
    }
    CHECK(sperre == 0);
  }
  return fertig;
}
int main() {
  speicher::init();
  for (int versatz = 0; versatz < 1700; versatz += 20) {   // zu jedem Zeitpunkt im Zyklus abgelegt
    nvs.clear();
    speicher::uchar(a, "level", 1 + versatz % 3);
    CHECK(nvs.empty());                                    // der Aufrufer schreibt nie selbst
    CHECK(laufe(1700) <= 1700 && nvs["level"][0] == 1 + versatz % 3);
    T += 20;
  }
  // Reihenfolge: sw (neu) darf nie hinter level landen; Gleiches direkt hintereinander zählt nur einmal
  nvs.clear();
  for (int i = 0; i < 50; i++) speicher::bytes(a, "p0", &i, sizeof(i));
  CHECK(speicher::kopf == speicher::ende);
  speicher::uchar(a, "level", 1); speicher::uchar(a, "x", 7); speicher::uchar(a, "level", 2); speicher::entferne(a, "x"); speicher::text(b, "vorlauf", ""); speicher::long64(b, "batT", -5);
  std::vector<std::string> folge;
  for (speicher::Auftrag *p = speicher::kopf; p; p = p->naechster) folge.push_back(p->key);
  CHECK((folge == std::vector<std::string>{"p0", "level", "x", "level", "x", "vorlauf", "batT"}));
  laufe(3400);
  int w; memcpy(&w, nvs["p0"].data(), 4); CHECK(w == 49 && nvs["level"][0] == 2 && !nvs.count("x") && nvs["batT"] == "-5" && !speicher::kopf && !speicher::ende && meldungen.empty());
  // Übernahme wird vorbereitet: warten
  md = control::Mode::Arming; speicher::uchar(a, "hold", 60); laufe(4000); CHECK(!nvs.count("hold")); md = control::Mode::Active; laufe(1700); CHECK(nvs.count("hold"));
  // Regelung aus: nach 15 s Stille sofort, davor nach spätestens 5 s; ebenso bei einem Bus ohne Pausen
  aus = true; stille = T - 20000; nvs.clear(); speicher::uchar(a, "a", 1); laufe(20); CHECK(nvs.count("a"));
  stille = T - 1000; speicher::uchar(a, "b", 1); CHECK(laufe(8000) >= 4900 && nvs.count("b")); aus = false;
  dauernd = true; speicher::uchar(a, "c", 1); uint32_t t = laufe(8000); CHECK(t >= 4900 && t <= 5200); dauernd = false;
  // Task stand lange (WLAN): danach trotzdem auf die Pause warten
  T += 1700 - (T - bus0) % 1700; speicher::uchar(a, "d", 1); speicher::tick(); T += 17000; speicher::tick(); CHECK(!nvs.count("d")); laufe(1700); CHECK(nvs.count("d"));
  // kein Speicher: sofort, Älteres zuerst; vor dem Neustart: alles sofort
  speicher::uchar(a, "e", 1); keinSpeicher = true; speicher::uchar(a, "e", 2); keinSpeicher = false; CHECK(nvs["e"][0] == 2 && !speicher::kopf);
  speicher::uchar(a, "f", 3); speicher::leeren(); CHECK(nvs["f"][0] == 3 && !speicher::kopf && sperre == 0);
  puts("Speicher-Test ok");
}
