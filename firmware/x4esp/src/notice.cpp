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
  strlcpy(e.when, prog::nowText().c_str(), sizeof(e.when));
  portENTER_CRITICAL(&mux);
  e.id = nextId++;
  ring[e.id % N] = e;
  portEXIT_CRITICAL(&mux);
  LOGF("MELDUNG %s: %s", lvl == FEHLER ? "Fehler" : "Hinweis", e.text);
}

int list(Entry *out, int max) {
  int n = 0;
  portENTER_CRITICAL(&mux);
  for (uint32_t id = nextId - 1; id >= 1 && n < max && id + N >= nextId; id--) {
    if (ring[id % N].id == id) out[n++] = ring[id % N];
    if (id == 1) break;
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
}  // namespace notice
