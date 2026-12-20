// Einstellungen in den Flash (NVS), ohne den Bus zu stören: Die Aufrufer legen nur ab und warten nie (viele halten control::Guard), geschrieben wird der
// Reihe nach in der nächsten langen Buspause (buszeit.h), meist binnen 2 s, spätestens nach etwa 5 s. Wird das Board vorher stromlos, gilt der
// Stand davor; die Reihenfolge bleibt immer gewahrt.
#pragma once
#include <Arduino.h>
#include <Preferences.h>

namespace speicher {
void init();
void tick();      // aus dem OTA-Task, alle 20 ms
void leeren();    // sofort alles schreiben: nur vor einem Neustart im Bypass
void bytes(Preferences &p, const char *key, const void *d, size_t n);
void uchar(Preferences &p, const char *key, uint8_t v);
void long64(Preferences &p, const char *key, int64_t v);
void text(Preferences &p, const char *key, const char *s);
void entferne(Preferences &p, const char *key);
}  // namespace speicher
