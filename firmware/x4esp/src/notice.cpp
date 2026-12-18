#include "notice.h"
#include <stdarg.h>
#include "log.h"
#include "prog.h"

namespace notice {
static constexpr int N = 24;
static Entry ring[N];
static uint32_t nextId = 1;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

void add(Level lvl, const char *fmt, ...) {
  Entry e = {};
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(e.text, sizeof(e.text), fmt, ap);
  va_end(ap);
  e.ms = millis();
  e.level = lvl;
  strlcpy(e.when, prog::stampText().c_str(), sizeof(e.when));
  e.count = 1;
  portENTER_CRITICAL(&mux);
  // Gleiche offene Meldung: zusammenfassen. Sonst freier Platz, dann die älteste in dieser Reihenfolge:
  // quittierter Hinweis, quittierter Fehler, offener Hinweis. Offene Fehler verdrängt nur ein neuer Fehler.
  int slot = -1, best = 99;
  for (int i = 0; i < N; i++) {
    const Entry &r = ring[i];
    if (r.id && !r.acked && r.level == lvl && !strcmp(r.text, e.text)) {
      slot = i;
      e.count = r.count < 65535 ? r.count + 1 : r.count;
      break;
    }
    int rank = !r.id ? 0 : (r.acked ? 1 : 3) + (r.level == FEHLER ? 1 : 0);
    if (rank < best || (rank == best && r.id < ring[slot].id)) {
      best = rank;
      slot = i;
    }
  }
  if (best == 4 && lvl != FEHLER && e.count == 1) slot = -1;   // lauter offene Fehler: Hinweis nur ins Log
  if (slot >= 0) {
    e.id = nextId++;
    ring[slot] = e;
  }
  portEXIT_CRITICAL(&mux);
  LOGF("MELDUNG %s: %s", lvl == FEHLER ? "Fehler" : "Hinweis", e.text);
}

int list(Entry *out, int max) {
  int n = 0;
  uint32_t below = UINT32_MAX;
  portENTER_CRITICAL(&mux);
  while (n < max) {   // neueste zuerst
    int k = -1;
    for (int i = 0; i < N; i++)
      if (ring[i].id && ring[i].id < below && (k < 0 || ring[i].id > ring[k].id)) k = i;
    if (k < 0) break;
    out[n++] = ring[k];
    below = ring[k].id;
  }
  portEXIT_CRITICAL(&mux);
  return n;
}

static int count(bool errorsOnly) {
  int n = 0;
  portENTER_CRITICAL(&mux);
  for (int i = 0; i < N; i++)
    if (ring[i].id && !ring[i].acked && (!errorsOnly || ring[i].level == FEHLER)) n++;
  portEXIT_CRITICAL(&mux);
  return n;
}
int unacked() { return count(false); }
bool unackedError() { return count(true) > 0; }

void ack(uint32_t id) {
  portENTER_CRITICAL(&mux);
  for (int i = 0; i < N; i++)
    if (ring[i].id && (id == 0 || ring[i].id == id)) ring[i].acked = true;
  portEXIT_CRITICAL(&mux);
}

void remove(uint32_t id) {
  portENTER_CRITICAL(&mux);
  for (int i = 0; i < N; i++)
    if (ring[i].id && ring[i].acked && (id == 0 || ring[i].id == id)) ring[i] = {};
  portEXIT_CRITICAL(&mux);
}
}  // namespace notice
