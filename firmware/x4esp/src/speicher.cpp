#include "speicher.h"
#include <stdlib.h>
#include "bus.h"
#include "buszeit.h"
#include "control.h"
#include "log.h"
#include "notice.h"

namespace speicher {
enum class Art : uint8_t { Bytes, UChar, Long64, Text, Entferne };
struct Auftrag {
  Auftrag *naechster;
  Preferences *p;
  char key[8];
  Art art;
  size_t n;
  uint8_t d[];
};
static Auftrag *kopf = nullptr, *ende = nullptr;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;   // schützt die Liste
static SemaphoreHandle_t mtx;                             // hält, wer schreibt: wahrt die Reihenfolge
struct Lock {
  Lock() { xSemaphoreTake(mtx, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mtx); }
};

static void schreibe(Preferences &p, const char *key, Art art, const void *d, size_t n) {
  bool ok = true;
  int64_t v;
  switch (art) {
    case Art::Bytes: ok = p.putBytes(key, d, n) == n; break;
    case Art::UChar: ok = p.putUChar(key, *(const uint8_t *)d) == 1; break;
    case Art::Long64:
      memcpy(&v, d, sizeof(v));
      ok = p.putLong64(key, v) == sizeof(v);
      break;
    case Art::Text: ok = p.putString(key, (const char *)d) == n - 1; break;
    case Art::Entferne: p.remove(key); break;   // fehlte er schon, ist es auch recht
  }
  if (ok) return;
  LOGF("SPEICHER %s nicht geschrieben", key);
  notice::add(notice::FEHLER, "Eine Einstellung liess sich nicht speichern (%s). Nach einem Neustart gilt der alte Wert.", key);
}
static bool einer() {   // unter Lock
  portENTER_CRITICAL(&mux);
  Auftrag *a = kopf;
  if (a) kopf = a->naechster;
  if (!kopf) ende = nullptr;
  portEXIT_CRITICAL(&mux);
  if (!a) return false;
  schreibe(*a->p, a->key, a->art, a->d, a->n);
  free(a);
  return true;
}

static void lege(Preferences &p, const char *key, Art art, const void *d, size_t n) {
  Auftrag *a = (Auftrag *)malloc(sizeof(Auftrag) + n);
  if (!a) {   // kein Speicher: sofort schreiben, vorher alles Ältere
    Lock l;
    while (einer()) {}
    schreibe(p, key, art, d, n);
    return;
  }
  a->naechster = nullptr;
  a->p = &p;
  strncpy(a->key, key, sizeof(a->key) - 1);
  a->key[sizeof(a->key) - 1] = 0;
  a->art = art;
  a->n = n;
  if (n) memcpy(a->d, d, n);
  // Derselbe Wert gleich noch einmal (Programmeditor, Schieber): nur der letzte zählt. Nur am Ende ersetzen, sonst änderte sich die Reihenfolge.
  portENTER_CRITICAL(&mux);
  bool ersetzt = ende && ende->p == a->p && ende->art == art && ende->n == n && !strcmp(ende->key, a->key);
  if (ersetzt) memcpy(ende->d, a->d, n);
  else {
    if (ende) ende->naechster = a;
    else kopf = a;
    ende = a;
  }
  portEXIT_CRITICAL(&mux);
  if (ersetzt) free(a);
}
void bytes(Preferences &p, const char *key, const void *d, size_t n) { lege(p, key, Art::Bytes, d, n); }
void uchar(Preferences &p, const char *key, uint8_t v) { lege(p, key, Art::UChar, &v, 1); }
void long64(Preferences &p, const char *key, int64_t v) { lege(p, key, Art::Long64, &v, sizeof(v)); }
void text(Preferences &p, const char *key, const char *s) { lege(p, key, Art::Text, s, strlen(s) + 1); }
void entferne(Preferences &p, const char *key) { lege(p, key, Art::Entferne, nullptr, 0); }

void init() { mtx = xSemaphoreCreateMutex(); }
void leeren() {
  Lock l;
  while (einer()) {}
}
void tick() {
  static uint32_t tVor = 0, wartet = 0;
  uint32_t now = millis(), d = now - tVor;
  tVor = now;
  if (!kopf) {
    wartet = 0;
    return;
  }
  wartet += d < 100 ? d : 100;   // stand dieser Task (WLAN), zählt das nicht als vergebliches Warten auf eine Pause
  if (control::mode() == control::Mode::Arming) return;   // Prüfimpulse nicht stören
  bool muss = wartet > 5000;     // kommt bei laufender Regelung nicht vor: nach jedem Zyklus (1,7 s, jeder 14. 3,4 s) ist eine Pause
  if (!muss && !buszeit::schreibpause(bus::msSinceCpuByte())) return;
  Lock l;
  do {
    if (!einer()) break;
  } while (buszeit::schreibpause(bus::msSinceCpuByte()));
  wartet = 0;
}
}  // namespace speicher
