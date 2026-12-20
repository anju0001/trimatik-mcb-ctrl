// Ersatz für src/speicher.cpp in Tests, die das Aufschieben nicht prüfen: schreibt sofort
#pragma once
#include "../../src/speicher.h"
void speicher::bytes(Preferences &p, const char *k, const void *d, size_t n) { p.putBytes(k, d, n); }
void speicher::uchar(Preferences &p, const char *k, uint8_t v) { p.putUChar(k, v); }
void speicher::entferne(Preferences &p, const char *k) { p.remove(k); }
