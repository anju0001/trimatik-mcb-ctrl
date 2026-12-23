// src/api.cpp: gibt den Status für mehrere Lagen aus, run_api.sh prüft ihn als JSON
#include <cmath>
#include <map>
#include "Arduino.h"
#include "../src/api.cpp"
#include "../src/texts.cpp"
uint32_t T = 5000;
int sperre = 0;
void lauf(uint32_t) {}
static std::map<int, int> el;
static uint32_t still = 100;
static bool panel = true, codOk = false, uhr = true;
static control::Level lv = control::Level::Aus;
static control::Mode md = control::Mode::Bypass;
static control::Effective ef = {{7, 9, 6, 1, 3, 5}, 0, 0x11, {}, {}, 0, 0, 0, false, 0, false};
control::Guard::Guard() {}
control::Guard::~Guard() {}
control::Mode control::mode() { return md; }
control::Level control::level() { return lv; }
control::Effective control::effective() { return ef; }
const char *control::modeName(Mode) { return "Bypass (mitlesen)"; }
const char *control::levelName(Level) { return "nur mitlesen"; }
bool control::espSwitches() { return false; }
bool control::stoerungBlinkt() { return false; }
bool bus::cpuValue(uint8_t e, uint8_t *v) { if (!el.count(e)) return false; *v = el[e]; return true; }
static uint32_t uhrAlt = 500;
uint32_t bus::uhrAgeMs(uint8_t) { return uhr ? uhrAlt : UINT32_MAX; }
uint32_t bus::msSinceCpuByte() { return still; }
bool codier::aktuell(uint8_t o[4]) { o[3] = 0x88; return codOk; }
static uint32_t panelAlt = 900;
matrix::Panel matrix::get() { Panel p = {}; p.valid = panel; p.tMs = T - panelAlt; return p; }
int notice::unacked() { return 2; }
bool prog::timeValid() { return uhr; }
bool temp::value(const char *r, float *c) { *c = 31.5f; return !strcmp(r, "vorlauf"); }
int main() {
  auto aus = [] { puts(api::status().c_str()); };
  aus();                                                                                        // noch nichts empfangen
  el = {{0x25, 0xC5}, {0x31, 0x81}, {0x32, 0xFF}, {0x33, 0x4D}, {0x35, 0x45}, {0x2F, 0}}; aus();   // normal
  codOk = true; el[0x2F] = 0x18; el[0x32] = 0x50; aus();                                                          // andere WW-Skala, Störung
  ef.s[2] = 0; ef.s[3] = 7; aus();                                                               // Warmwasser aus, Diagnose
  still = 20000; aus(); still = 100; panelAlt = uhrAlt = 70000; aus(); still = 20000; panel = uhr = false; aus();                                                     // Regelung aus
  return 0;
}
