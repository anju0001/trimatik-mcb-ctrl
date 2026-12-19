// src/hist.cpp: Archiv über Neustarts, Ringüberlauf, Stromausfall mitten im Schreiben/Löschen. run_hist.sh
#include <cmath>
#include <ctime>
#include <cstring>
#include <algorithm>
#include "Arduino.h"
#define ps_calloc calloc
#define pdMS_TO_TICKS(x) (x)
#ifndef constrain
#define constrain(a, lo, hi) ((a) < (lo) ? (lo) : (a) > (hi) ? (hi) : (a))
#endif
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) (void)(x)
#define portEXIT_CRITICAL(x) (void)(x)
static uint32_t min(uint32_t a, uint32_t b) { return a < b ? a : b; }
static void vTaskDelay(int) {}
static int xTaskCreatePinnedToCore(void (*)(void *), const char *, int, void *, int, void *, int) { return 1; }
static int64_t zeitOffset = 0;
static int64_t uhr(void *);
#define time(x) uhr(x)
#include "../src/hist.cpp"
#undef time
uint32_t T = 0;
static int64_t uhr(void *) { return zeitOffset ? zeitOffset + T / 1000 : 1000; }
int sperre = 0, geloescht = 0;
void lauf(uint32_t) {}
esp_partition_t partition = {32 * 4096};
std::vector<uint8_t> flash(32 * 4096, 0xFF);
static bool aktiv = false;
static int meldungen = 0;
static float kessel = 50;
void logbuf::printf(const char *, ...) {}
void notice::add(Level, const char *, ...) { meldungen++; }
control::Mode control::mode() { return aktiv ? Mode::Active : Mode::Bypass; }
control::Effective control::effective() { return {}; }
bool bus::active() { return aktiv; }
static uint32_t ruhe = 100;
uint32_t bus::msSinceCpuByte() { return ruhe; }
static bool probe = false;
bool freigabe::offen() { return probe; }
bool bus::cpuValue(uint8_t e, uint8_t *v) { if (e != 0x33) return false; *v = (uint8_t)(kessel * 2); return true; }
bool temp::value(const char *r, float *c) { *c = -12.3f; return !strcmp(r, "vorlauf"); }
#define CHECK(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s (cur %u slot %u frei %u)\n", __LINE__, #x, (unsigned)hist::cur, (unsigned)hist::slot, (unsigned)hist::frei); exit(1); } } while (0)
using namespace hist;
static int64_t wand = 1797600000;
static void start(bool uhrDa = true) {
  T = 0; tLast = 0; geladen = vollGemeldet = false; gesichert = 720; map = nullptr;
  for (Series &r : ser) { r.tStart = 0; r.written = r.von = r.size; memset(r.sum, 0, sizeof(r.sum)); memset(r.cnt, 0, sizeof(r.cnt)); for (int i = 0; i < r.size; i++) r.buf[i] = Row{{111, 111, 111, 111, 111, 111}, 11}; }
  zeitOffset = uhrDa ? wand : 0;
  init(); finde();
}
static void laufe(uint32_t s) {
  for (uint32_t i = 0; i < s; i += 10) { T += 10000; wand += 10; tick(); for (int k = 0; k < 10 && pflege(); k++) {} }
}
static int zeilen(Series &r) { return (int)min(r.written - r.von, r.size); }
static Row &zeile(Series &r, int alt) { return r.buf[(r.written - 1 - alt) % r.size]; }   // 0 = neueste
static int gueltig() { int n = 0; uint32_t t; Row z; for (uint32_t s = 0; s < sektoren(); s++) for (uint32_t i = 0; i < JE; i++) n += entpacke(sektor(s) + i * ZEILE, &t, &z); return n; }
static bool geordnet() { uint32_t t, v = 0; Row z; for (uint32_t s = 0; s < sektoren(); s++) for (uint32_t i = 0; i < JE; i++) if (entpacke(sektor(s) + i * ZEILE, &t, &z)) { if (t <= v) return false; v = t; } return true; }
int main() {
  { uint8_t z[16]; Row a = {{-2047, 2047, NONE, 0, -1, 955}, 37}, b; uint32_t t; packe(z, 1797600123, a); CHECK(entpacke(z, &t, &b) && t == 1797600123 && !memcmp(&a, &b, sizeof(a))); for (int i = 0; i < 128; i++) { z[i / 8] ^= 1 << i % 8; CHECK(!entpacke(z, &t, &b)); z[i / 8] ^= 1 << i % 8; } }
  // erster Start, leerer Flash
  start(); CHECK(cur == 31 && frei == 31); laufe(3600); CHECK(zeilen(ser[0]) == 30 && gueltig() == 30 && cur == 0 && slot == 30);
  // Neustart nach 5 min Pause: 24 h und 7 Tage wieder da, Lücke bleibt Lücke
  kessel = 70; wand += 300; start(); CHECK(cur == 0 && slot == 30); laufe(240);
  CHECK(zeilen(ser[0]) == 2 + 30 + 2 || zeilen(ser[0]) == 2 + 30 + 3);
  CHECK(zeile(ser[0], 0).v[1] == 700 && zeile(ser[0], 2).v[1] == NONE && zeile(ser[0], 6).v[1] == 500 && zeile(ser[0], 6).v[4] == -123 && zeile(ser[0], 6).v[0] == NONE);
  CHECK(zeilen(ser[1]) >= 4 && zeile(ser[1], 1).v[1] == 500);
  // Uhrzeit fehlt zunächst: nichts schreiben, danach mit richtiger Zeit nachholen
  start(false); int v = gueltig(); laufe(1200); CHECK(gueltig() == v); zeitOffset = wand - T / 1000; laufe(120); CHECK(gueltig() == v + 11 && geordnet());
  // viele Neustarts zu krummen Zeiten: höchstens je ein unvollständiges Fenster fehlt, nie doppelt, immer geordnet
  for (int i = 0; i < 60; i++) { wand += 7; start(); laufe(1000 + i * 70); CHECK(geordnet()); }
  int belegt = 0; for (int i = 0; i < zeilen(ser[0]); i++) belegt += zeile(ser[0], i).v[1] != NONE;
  CHECK(belegt > 600);
  // Ring läuft mehrfach über, im Mitlesen wird nachgelöscht
  laufe(86400 * 12); CHECK(geordnet() && sektoren() >= 16 && sektoren() <= 17 && geloescht > 10 && meldungen == 0 && zeilen(ser[0]) == 720 && zeilen(ser[1]) == 672);
  start(); laufe(130); CHECK(zeilen(ser[0]) >= 715 && zeile(ser[0], 5).v[1] == 700 && zeilen(ser[1]) >= 480);   // hier passen nur 16 Sektoren ≈ 5,7 Tage ins Archiv
  // ESP steuert dauernd: nie löschen, Vorrat aufbrauchen, melden, ein Sektor bleibt leer; danach geht es weiter
  aktiv = true; int g = geloescht; laufe(86400 * 12); CHECK(geloescht == g && frei == 1 && meldungen == 1 && zeilen(ser[0]) == 720 && geordnet());
  uint32_t c = cur; start(); CHECK(cur == c && frei == 1); aktiv = false; laufe(3600); CHECK(frei >= 15 && geordnet() && zeile(ser[0], 0).v[1] == 700);
  // Strom weg mitten im Schreiben und mitten im Löschen
  flash[cur * SEK + slot * ZEILE] = 0x12; v = gueltig(); start(); CHECK(gueltig() == v); laufe(240); CHECK(gueltig() == v + 2 && geordnet());
  { uint32_t s = (cur + 1 + frei) % N; for (int i = 0; i < 2000; i++) flash[s * SEK + i] = 0xFF; } c = cur; start(); CHECK(cur == c); laufe(86400 * 3); CHECK(geordnet());
  // Uhr sprang zurück: Schreibstelle bleibt richtig
  c = cur; uint32_t sl = slot; wand -= 86400 * 2; start(); CHECK(cur == c && slot == sl); laufe(240); CHECK(cur == c || slot < JE);
  // fremder Inhalt: in der Probezeit und mitten im Buszyklus nicht löschen, sonst höchstens ein Sektor je Sekunde
  for (auto &b : flash) b = 0x5A;
  start(); g = geloescht; probe = true; laufe(200); CHECK(frei == 0 && geloescht == g); probe = false; ruhe = 30; laufe(200); CHECK(geloescht == g);
  ruhe = 100; laufe(10); CHECK(geloescht == g + 1); laufe(600); CHECK(frei >= 14 && gueltig() > 0 && zeilen(ser[0]) == 8);
  ruhe = 20000; laufe(600); CHECK(geordnet());
  puts("Verlauf-Test ok");
}
