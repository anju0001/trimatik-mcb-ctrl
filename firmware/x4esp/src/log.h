// Ringpuffer für Textzeilen (aus Tasks, nicht aus ISRs). Abruf über die Web-Schnittstelle (/log).
#pragma once
#include <Arduino.h>

namespace logbuf {
void init();
void printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
// Zeilen mit laufender Nummer > since; gibt die höchste gelieferte Nummer in *last zurück
String dump(uint32_t since, uint32_t *last);
}  // namespace logbuf

#define LOGF(...) logbuf::printf(__VA_ARGS__)
