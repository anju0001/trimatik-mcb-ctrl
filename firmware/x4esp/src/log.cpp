#include "log.h"
#include <stdarg.h>

namespace logbuf {
static constexpr int N = 400, LEN = 112;
static char lines[N][LEN];
static uint32_t seqs[N];
static uint32_t seq = 0;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

void init() { memset(seqs, 0, sizeof(seqs)); }

void printf(const char *fmt, ...) {
  char tmp[LEN];
  uint32_t ms = millis();
  int n = snprintf(tmp, sizeof(tmp), "%lu.%03lu ", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000));
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(tmp + n, sizeof(tmp) - n, fmt, ap);
  va_end(ap);
  portENTER_CRITICAL(&mux);
  uint32_t s = ++seq;
  memcpy(lines[s % N], tmp, LEN);
  seqs[s % N] = s;
  portEXIT_CRITICAL(&mux);
}

String dump(uint32_t since, uint32_t *last) {
  String out;
  uint32_t top;
  portENTER_CRITICAL(&mux);
  top = seq;
  portEXIT_CRITICAL(&mux);
  uint32_t from = (top > N - 1) ? top - (N - 1) : 1;
  if (since + 1 > from) from = since + 1;
  out.reserve((top - from + 1) * 48);
  char tmp[LEN];
  for (uint32_t s = from; s <= top; s++) {
    portENTER_CRITICAL(&mux);
    bool ok = seqs[s % N] == s;
    if (ok) memcpy(tmp, lines[s % N], LEN);
    portEXIT_CRITICAL(&mux);
    if (!ok) continue;
    out += tmp;
    out += '\n';
  }
  if (last) *last = top;
  return out;
}
}  // namespace logbuf
