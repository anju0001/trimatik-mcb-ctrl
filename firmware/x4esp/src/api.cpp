#include "api.h"
#include <math.h>
#include <time.h>
#include "esp_timer.h"
#include "bus.h"
#include "codier.h"
#include "control.h"
#include "matrix.h"
#include "notice.h"
#include "prog.h"
#include "temp.h"
#include "texts.h"
#include "version.h"

namespace api {
static String zahl(bool da, float v, const char *form) {
  if (!da || isnan(v)) return "null";
  char t[24];
  snprintf(t, sizeof(t), form, (double)v);
  return t;
}
static const char *ja(bool da, bool v) { return !da ? "null" : v ? "true" : "false"; }

String status() {
  control::Guard g;
  control::Effective e = control::effective();
  control::Mode m = control::mode();
  bool bus = bus::msSinceCpuByte() < 15000, aktiv = m == control::Mode::Active;
  bool werte = bus && e.s[3] < 6;   // S4-Diagnose: 1F 3n sind dann Sollwerte, 1F 25 kein Relaisstatus
  uint8_t v = 0;
  String j = "{\"api\":1,\"version\":\"" FW_VERSION "\",\"zeit\":";
  j += prog::timeValid() ? String((uint32_t)time(nullptr)) : String("null");
  j += String(",\"laufzeit_s\":") + String((uint32_t)(esp_timer_get_time() / 1000000));
  j += String(",\"betrieb\":{\"modus\":\"") + control::modeName(m) + "\",\"steuerung\":\"" + control::levelName(control::level()) + "\",\"esp_steuert\":" + ja(true, aktiv) + "}";

  auto halb = [&](uint8_t a) {
    bool da = werte && bus::cpuValue(a, &v) && v != 0xFF;
    return zahl(da, v / 2.0f, "%.1f");
  };
  auto fuehler = [](const char *rolle) {
    float c = NAN;
    bool da = temp::value(rolle, &c);
    return zahl(da, c, "%.2f");
  };
  bool da = werte && bus::cpuValue(0x31, &v) && v != 0xFF;
  j += String(",\"temperaturen\":{\"aussen\":") + zahl(da, (int8_t)v / 4.0f, "%.2f");
  j += String(",\"kessel\":") + halb(0x33) + ",\"warmwasser\":" + halb(0x35) + ",\"mischer\":" + halb(0x32);
  j += String(",\"vorlauf\":") + fuehler("vorlauf") + ",\"ruecklauf\":" + fuehler("ruecklauf") + "}";

  bool mischer = bus::cpuValue(0x32, &v) && v != 0xFF;   // ohne Mischerkreis setzt die Regelung die Bits trotzdem
  da = werte && bus::cpuValue(0x25, &v);
  static const struct { const char *name; uint8_t bit; } REL[] = {{"brenner", 0x01}, {"heizkreispumpe", 0x40}, {"mischerkreispumpe", 0x80}, {"speicherladepumpe", 0x04},
                                                                  {"zirkulationspumpe", 0x08}, {"mischer_auf", 0x20}, {"mischer_zu", 0x10}};
  j += ",\"relais\":{";
  for (auto &r : REL) j += String(&r == REL ? "\"" : ",\"") + r.name + "\":" + ja(da && (mischer || !(r.bit & 0xB0)), v & r.bit);

  da = bus && (e.kanalFromProg || bus::uhrAgeMs(0x45) < 60000);
  static const struct { const char *name; uint8_t bits; } KAN[] = {{"heizkreis", 0x11}, {"mischerkreis", 0x22}, {"warmwasser", 0x44}, {"zirkulation", 0x88}};
  j += "},\"zeitprogramm\":{";
  for (auto &k : KAN) j += String(&k == KAN ? "\"" : ",\"") + k.name + "\":" + ja(da && (mischer || k.bits != 0x22), e.kanal & k.bits);

  // Was für die Regelung gilt: Sollwerte des ESP oder die Knöpfe am Panel
  matrix::Panel p = matrix::get();
  da = bus && ((aktiv && control::espSwitches()) || (p.valid && (int32_t)(millis() - p.tMs) < 60000));
  uint8_t cod[4];
  int ww = codier::aktuell(cod) && cod[3] & 8 ? 50 : 30;   // Codierung 23
  String neigung = texts::switchValue(4, e.s[4]);
  for (char &c : neigung)
    if (c == ',') c = '.';
  j += String("},\"einstellungen\":{\"raum_normal_k\":") + zahl(da, (int)e.s[0] - 7, "%.0f") + ",\"raum_reduziert_k\":" + zahl(da, (int)e.s[1] - 9, "%.0f");
  j += String(",\"warmwasser_ein\":") + ja(da, e.s[2] != 0) + ",\"warmwasser_soll\":" + zahl(da && e.s[2] != 0, ww + 2 * e.s[2], "%.0f");
  j += String(",\"programm\":") + (da ? String("\"") + texts::switchValue(3, e.s[3]) + "\"" : String("null"));
  j += String(",\"neigung\":") + (da ? neigung : String("null")) + ",\"niveau\":" + zahl(da, (int)e.s[5] * 3 - 12, "%.0f");

  da = bus && bus::cpuValue(0x2F, &v);
  char code[8];
  snprintf(code, sizeof(code), "\"%02X\"", v);
  j += String("},\"stoerung\":{\"aktiv\":") + ja(bus, control::stoerungBlinkt() || (da && v)) + ",\"code\":" + (da && v ? code : "null") + "}";
  j += String(",\"meldungen_offen\":") + String(notice::unacked()) + ",\"bus_ok\":" + ja(true, bus) + "}";
  return j;
}
}  // namespace api
