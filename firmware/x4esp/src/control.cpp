#include "control.h"
#include <Preferences.h>
#include "bus.h"
#include "config.h"
#include "hw.h"
#include "log.h"
#include "matrix.h"
#include "notice.h"
#include "prog.h"
#include "texts.h"
#include "esp_system.h"
#include "esp_timer.h"

namespace control {
static Preferences prefs;
static Mode md = Mode::Boot;
static Level lvl = Level::Aus;
static String fault = "";
static uint32_t tMode = 0, tKick = 0, faultCount = 0, tActiveStable = 0;
static uint8_t readbackFails = 0;
static uint32_t lastHbCpu = 0, lastHbMatrix = 0, tHbCheck = 0, tProbe = 0, tRelay = 0;
static bool relayRequested = false;
static constexpr uint32_t PROBE_EVERY_MS = 10000, NOJUMPER_RETRY_MS = 60000;

// Sollwerte
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
struct SwStore { uint8_t s[6]; uint8_t pumps; uint8_t valid; };
static SwStore sw = {};
static uint8_t kMask = 0, kVal = 0, kProgAtSet = 0;
static volatile uint8_t baseKanal = 0;      // ESP-Programm bzw. Schaltuhr
static volatile bool baseValid = false, baseFromProg = false;

// Erkennung von Bedienungen am Original (für Hinweise)
static matrix::Panel lastPanel = {};
static bool lastUhrKanalKnown = false, lastCodier = false;
static uint8_t lastUhrKanal = 0;

// Boot-Schleifen-Zähler (überlebt Software-Resets, nicht Stromausfall)
RTC_NOINIT_ATTR static uint32_t rtcMagic, rtcBadResets;
static constexpr uint32_t MAGIC = 0x58344553;  // "X4ES"

// Störungsblinken an X4-19/20 (grün/rot im Wechsel)
static bool lastG = false, lastR = false, blink = false;
static uint32_t tToggleWin = 0, toggles = 0;

const char *modeName(Mode m) {
  switch (m) {
    case Mode::Boot: return "Start";
    case Mode::Bypass: return "Bypass (mitlesen)";
    case Mode::Arming: return "Uebernahme vorbereiten";
    case Mode::Active: return "ESP aktiv";
    case Mode::NoJumper: return "Bypass (JP1 gezogen?)";
    case Mode::Locked: return "gesperrt (Bypass)";
  }
  return "?";
}

const char *levelName(Level l) {
  switch (l) {
    case Level::Aus: return "nur mitlesen";
    case Level::Voll: return "Vollsteuerung";
    case Level::Kanaele: return "nur Kanaele/Programme (Schaltuhr-Ersatz)";
    case Level::Schalter: return "nur Schalter";
  }
  return "?";
}

bool espSwitches() { return lvl == Level::Voll || lvl == Level::Schalter; }
bool espKanaele() { return lvl == Level::Voll || lvl == Level::Kanaele; }

static void setMode(Mode m) {
  if (m == md) return;
  LOGF("MODUS %s -> %s", modeName(md), modeName(m));
  md = m;
  tMode = millis();
}

static void goBypass() {
  bus::setActive(false);   // erst nicht mehr antworten/weiterreichen ...
  hw::relayOff();          // ... dann Relais ab; ohne Kick sperrt U6 nach ≈ 0,47 s auch /OE und Q4
  relayRequested = false;
}

// Relais ziehen nicht an bzw. sind abgefallen: JP1 gezogen (gewollter Bypass) oder K5 defekt. Kein Fehlerzähler.
static void noJumper() {
  if (md != Mode::NoJumper)
    notice::add(notice::HINWEIS, "Relais ziehen nicht an (JP1 gezogen?). Regelung arbeitet wie original, ESP liest nur mit. "
                                 "Neuer Versuch jede Minute.");
  fault = "JP1 gezogen? (Pruefimpuls fehlt an IO48)";
  goBypass();
  setMode(Mode::NoJumper);
}

static void failed(const char *why) {
  fault = why;
  faultCount++;
  goBypass();
  setMode(faultCount >= 5 ? Mode::Locked : Mode::Bypass);
  notice::add(notice::FEHLER, "%s. Regelung arbeitet wie original (Bypass).%s", why,
              md == Mode::Locked ? " Nach mehreren Fehlern gesperrt: in den Einstellungen entsperren." : "");
}

static void saveSw() { prefs.putBytes("sw", &sw, sizeof(sw)); }

void init() {
  prefs.begin("x4", false);
  uint8_t l = prefs.getUChar("level", 0);
  lvl = l <= 3 ? (Level)l : Level::Aus;
  hw::setRelayHold(prefs.getUChar("hold", cfgc::RELAY_HOLD_DEFAULT));
  if (prefs.getBytes("sw", &sw, sizeof(sw)) != sizeof(sw)) memset(&sw, 0, sizeof(sw));

  esp_reset_reason_t r = esp_reset_reason();
  bool bad = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT ||
             r == ESP_RST_BROWNOUT;
  if (rtcMagic != MAGIC || r == ESP_RST_POWERON) {
    rtcMagic = MAGIC;
    rtcBadResets = 0;
  }
  if (bad) rtcBadResets++;
  LOGF("START Reset-Grund %d, Fehler-Resets in Folge %lu, Steuerung %s, Halten %u %%", (int)r,
       (unsigned long)rtcBadResets, levelName(lvl), hw::relayHold());
  md = Mode::Boot;
  tMode = millis();
  if (bad) notice::add(notice::FEHLER, "ESP wurde nach einem Fehler neu gestartet (Grund %d).", (int)r);
  if (rtcBadResets >= cfgc::BOOTLOOP_MAX) {
    fault = "mehrere Fehler-Resets hintereinander";
    setMode(Mode::Locked);
    notice::add(notice::FEHLER, "Mehrere Fehler-Neustarts hintereinander: Uebernahme gesperrt. In den Einstellungen entsperren.");
  }
}

Mode mode() { return md; }
String lastFault() { return fault; }
Level level() { return lvl; }
bool stoerungBlinkt() { return blink; }

void setLevel(Level l) {
  if (l == lvl) return;
  LOGF("EINST Steuerung %s -> %s", levelName(lvl), levelName(l));
  lvl = l;
  prefs.putUChar("level", (uint8_t)l);
}

void setRelayHold(uint8_t pct) {
  hw::setRelayHold(pct);
  prefs.putUChar("hold", hw::relayHold());
  LOGF("EINST Relais halten %u %%", hw::relayHold());
}

void unlock() {
  rtcBadResets = 0;
  faultCount = 0;
  fault = "";
  if (md == Mode::Locked) setMode(Mode::Bypass);
}

void forceBypass(const char *why) {
  LOGF("BYPASS erzwungen: %s", why);
  goBypass();
  if (md != Mode::Locked && md != Mode::Boot) setMode(Mode::Bypass);
}

// ---------- Sollwerte ----------
bool setSwitch(uint8_t idx, uint8_t code) {
  if (idx > 5 || !espSwitches()) return false;
  portENTER_CRITICAL(&mux);
  sw.s[idx] = code & 0x0F;
  portEXIT_CRITICAL(&mux);
  saveSw();
  LOGF("SOLL %s = %s", texts::switchName(idx), texts::switchValue(idx, code).c_str());
  return true;
}

bool setPumps(uint8_t bits) {
  if (!espSwitches()) return false;
  portENTER_CRITICAL(&mux);
  sw.pumps = bits & 0x06;
  portEXIT_CRITICAL(&mux);
  saveSw();
  LOGF("SOLL %s", texts::pumpsText(bits).c_str());
  return true;
}

bool setKanal(uint8_t mask, uint8_t value) {
  if (!espKanaele()) return false;
  portENTER_CRITICAL(&mux);
  kMask = mask;
  kVal = value & mask;
  kProgAtSet = baseKanal;
  portEXIT_CRITICAL(&mux);
  LOGF("HAND Kanal Maske %02X Wert %02X (bis zum naechsten Schaltpunkt)", mask, value & mask);
  return true;
}

void clearKanal() {
  portENTER_CRITICAL(&mux);
  kMask = 0;
  portEXIT_CRITICAL(&mux);
}

bool kanalAnswer(uint8_t *out) {
  // läuft im Bus-Task: nur kurze Rechnung
  portENTER_CRITICAL(&mux);
  uint8_t m = baseFromProg ? kMask : 0, v = kVal, b = baseKanal;
  bool ok = baseValid;
  portEXIT_CRITICAL(&mux);
  if (!ok) return false;
  *out = (b & ~m) | (v & m);
  return true;
}

// Grundlage der Kanäle: ESP-Programm (Voll/Kanaele, mit gültiger Uhrzeit), sonst Kanalbyte der Schaltuhr.
// Handvorgabe eines Kanals endet am nächsten Schaltpunkt seines Programms.
static void updateBase() {
  uint8_t k = 0;
  bool fromProg = espKanaele() && prog::kanal(&k);
  bool valid = fromProg || bus::uhrValue(0x45, &k);
  uint8_t ended = 0;
  portENTER_CRITICAL(&mux);
  if (fromProg && baseFromProg) {
    uint8_t changed = (k ^ kProgAtSet) & kMask;
    for (uint8_t bits : prog::CH_BITS)
      if (changed & bits) ended |= bits;
    kMask &= ~ended;
  }
  if (fromProg != baseFromProg) kProgAtSet = k;
  baseKanal = k;
  baseValid = valid;
  baseFromProg = fromProg;
  portEXIT_CRITICAL(&mux);
  if (ended) LOGF("SCHALTPUNKT Programm -> Handvorgabe Kanal %02X beendet", ended);
}

Effective effective() {
  matrix::Panel p = matrix::get();
  uint8_t u = 0;
  bus::uhrValue(0x45, &u);
  bool act = md == Mode::Active;
  bool espSw = espSwitches();
  Effective e;
  portENTER_CRITICAL(&mux);
  memcpy(e.espS, sw.s, 6);
  e.espPumps = sw.pumps;
  for (int i = 0; i < 6; i++) e.s[i] = (act && espSw) ? sw.s[i] : p.s[i];
  e.pumps = (act && espSw) ? sw.pumps : p.pumps;
  uint8_t m = baseFromProg ? kMask : 0;
  e.kanal = act ? (uint8_t)((baseKanal & ~m) | (kVal & m)) : u;
  e.ovKanalMask = m;
  e.kanalFromProg = act && baseFromProg;
  portEXIT_CRITICAL(&mux);
  return e;
}

// ---------- Bedienungen am Original erkennen (ESP hat Vorrang -> nur Hinweis) ----------
static void watchOriginal(const matrix::Panel &p) {
  bool act = md == Mode::Active;
  if (p.valid && lastPanel.valid && p.bursts != lastPanel.bursts) {
    for (int i = 0; i < 6; i++) {
      if (p.s[i] == lastPanel.s[i]) continue;
      if (act && espSwitches())
        notice::add(notice::HINWEIS, "%s am Panel auf %s gestellt - ignoriert, der ESP steuert (gilt: %s).",
                    texts::switchName(i), texts::switchValue(i, p.s[i]).c_str(), texts::switchValue(i, sw.s[i]).c_str());
      else
        LOGF("PANEL %s -> %s", texts::switchName(i), texts::switchValue(i, p.s[i]).c_str());
    }
    if (p.pumps != lastPanel.pumps && act && espSwitches())
      notice::add(notice::HINWEIS, "Pumpenschalter verstellt (%s) - ignoriert, der ESP steuert.", texts::pumpsText(p.pumps).c_str());
  }
  if (p.valid) lastPanel = p;

  uint8_t u;
  if (bus::uhrValue(0x45, &u)) {
    if (lastUhrKanalKnown && u != lastUhrKanal) {
      if (act && espKanaele() && baseFromProg)
        notice::add(notice::HINWEIS, "Schaltuhr: Kanaele geaendert (%s) - ignoriert, es gelten die ESP-Programme.",
                    texts::kanalText(u).c_str());
      else
        LOGF("UHR Kanaele %s", texts::kanalText(u).c_str());
    }
    lastUhrKanal = u;
    lastUhrKanalKnown = true;
  }
  static uint8_t lastErr = 0;
  uint8_t ec;
  if (bus::cpuValue(0x2F, &ec) && ec != lastErr) {
    if (ec) notice::add(notice::FEHLER, "Regelung meldet Fehler %02X (Sensor %u, %s).", ec, ec >> 4,
                        (ec & 0x08) ? "Unterbrechung" : "Kurzschluss");
    else LOGF("Fehlercode der Regelung geloescht");
    lastErr = ec;
  }
  uint8_t s7;
  bool codier = bus::uhrValue(0x7F, &s7) && (s7 & 0x04);
  if (codier && !lastCodier)
    notice::add(notice::HINWEIS, "Codierebene an der Schaltuhr geoeffnet: Codierungen gehen direkt an die Regelung.");
  lastCodier = codier;
}

// ---------- Sicherheitsprüfungen ----------
static void watchLeds() {
  bool g = hw::ledGreen(), r = hw::ledRed();
  uint32_t now = millis();
  if (g != lastG || r != lastR) {
    LOGF("LED gruen=%d rot=%d", g, r);   // Zeitstempel im Log -> Blinkfrequenz am Prototyp bestimmen
    if (g != r) toggles++;   // im Wechsel: genau eine an
    lastG = g;
    lastR = r;
  }
  if (now - tToggleWin >= 10000) {
    bool b = toggles >= 6;   // TODO Prototyp: Blinkfrequenz der Störung messen und Schwelle anpassen
    if (b && !blink) LOGF("LED Wechselblinken erkannt (%lu Wechsel in 10 s)", (unsigned long)toggles);
    if (!b && blink) LOGF("LED Wechselblinken vorbei");
    blink = b;
    toggles = 0;
    tToggleWin = now;
  }
}

static bool tasksAlive() {
  uint32_t now = millis();
  if (now - tHbCheck < 500) return true;
  tHbCheck = now;
  uint32_t c = bus::heartbeat(), m = matrix::heartbeat();
  bool ok = c != lastHbCpu && m != lastHbMatrix;
  lastHbCpu = c;
  lastHbMatrix = m;
  return ok;
}

// Blinken hat auch harmlose Ursachen (NOTES.md): S4-Diagnosestellung (Code 6–15) und gemeldete Fehler der CPU (3F 2F ee,
// z. B. Fühler, Fernbedienung). Nur Blinken OHNE diese Erklärung deutet auf den ESP (Uhr-Antworten nicht angenommen).
static bool blinkExplained(String *why) {
  Effective e = effective();
  if (e.s[3] >= 6) { *why = "S4 steht auf Diagnose " + String(e.s[3] - 5); return true; }
  uint8_t ec;
  if (bus::cpuValue(0x2F, &ec) && ec != 0) {
    char b[8];
    snprintf(b, sizeof(b), "%02X", ec);
    *why = String("Fehlercode der Regelung ") + b + " (Sensor " + String(ec >> 4) + (ec & 0x08 ? ", Unterbrechung)" : ", Kurzschluss)");
    return true;
  }
  return false;
}

static bool readyForTakeover() {
  matrix::Panel p = matrix::get();
  uint8_t v;
  if (!p.valid || millis() - p.tMs > 5000) return false;   // Panel gelesen
  if (!bus::uhrValue(0x7F, &v) || !bus::uhrValue(0x45, &v)) return false;   // Uhr bekannt (Rückfall)
  String why;
  return !blink || blinkExplained(&why);
}

static void kick() {
  // Ab dem Vorbereiten die Zielwerte (ESP- bzw. Panelwerte je Level) in die 595 – genau das sieht die CPU nach dem Umschalten
  matrix::Panel p = matrix::get();
  bool espSw = espSwitches();
  uint8_t s[6], pumps;
  portENTER_CRITICAL(&mux);
  for (int i = 0; i < 6; i++) s[i] = espSw ? sw.s[i] : p.s[i];
  pumps = espSw ? sw.pumps : p.pumps;
  portEXIT_CRITICAL(&mux);
  uint8_t b[4] = {(uint8_t)(s[0] | s[3] << 4), (uint8_t)(s[1] | s[4] << 4), (uint8_t)(s[2] | s[5] << 4), pumps};
  if (hw::latch595(b)) readbackFails = 0;
  else if (++readbackFails >= cfgc::READBACK_FAIL_MAX) failed("Ruecklesen der Schalterausgaenge (595) fehlerhaft");
}

static void startArming() {
  // Erste Übernahme der Schalter: ESP-Sollwerte = aktuelle Panelstellung (danach dauerhaft gespeichert)
  if (espSwitches() && !sw.valid) {
    matrix::Panel p = matrix::get();
    portENTER_CRITICAL(&mux);
    memcpy(sw.s, p.s, 6);
    sw.pumps = p.pumps;
    sw.valid = 1;
    portEXIT_CRITICAL(&mux);
    saveSw();
    notice::add(notice::HINWEIS, "ESP uebernimmt die Schalter erstmals mit der aktuellen Panelstellung.");
  }
  readbackFails = 0;
  setMode(Mode::Arming);
}

void loop() {
  uint32_t now = millis();
  hw::relayTick();
  watchLeds();
  updateBase();
  matrix::Panel p = matrix::get();
  watchOriginal(p);
  bool alive = tasksAlive();
  bool on = lvl != Level::Aus;
  if ((md == Mode::Arming || md == Mode::Active) && now - tKick >= cfgc::KICK_MS) {
    tKick = now;
    kick();   // kann failed() auslösen
  }

  switch (md) {
    case Mode::Boot:
      if (now - tMode >= cfgc::BOOT_BYPASS_MS) setMode(Mode::Bypass);
      break;
    case Mode::Bypass:
      if (on && now - tMode >= 5000 && readyForTakeover()) startArming();
      break;
    case Mode::Arming:
      // 595 laufen schon mit den Zielwerten (/OE frei); Relais erst kurz nach einem Matrix-Burst und in einer Buspause
      if (!on || !readyForTakeover()) { goBypass(); setMode(Mode::Bypass); break; }
      if (!relayRequested) {
        uint32_t sinceRow = matrix::msSinceRowEdge();
        bool quietA = (esp_timer_get_time() - hw::lastEchoUs()) > 3000;   // Uhrantwort (im Bypass an IO48) vorbei
        if (now - tMode >= 300 && sinceRow >= 3 && sinceRow <= 40 && bus::msSinceCpuByte() >= 12 && quietA) {
          hw::relayOn();
          relayRequested = true;
          tRelay = now;
        } else if (now - tMode > 10000) {
          failed("Keine Luecke zum Umschalten gefunden");
        }
      } else if (now - tRelay >= 10) {
        // Relais angesteuert: zieht K5 wirklich (JP1 steckt)? Erst dann antworten und weiterreichen.
        if (bus::probeA()) {
          bus::setActive(true);
          tActiveStable = now;
          tProbe = now;
          setMode(Mode::Active);
          notice::add(notice::HINWEIS, "ESP steuert jetzt: %s.", levelName(lvl));
        } else if (bus::msSinceCpuByte() >= 12 || now - tRelay > 200) {
          noJumper();
        }
      }
      break;
    case Mode::NoJumper:
      if (!on) { setMode(Mode::Bypass); break; }
      if (now - tMode >= NOJUMPER_RETRY_MS && readyForTakeover()) startArming();   // für die Regelung unsichtbar
      break;
    case Mode::Active:
      if (!on) {
        goBypass();
        setMode(Mode::Bypass);
        notice::add(notice::HINWEIS, "Steuerung durch den ESP ausgeschaltet: Regelung arbeitet wie original.");
        break;
      }
      if (now - tProbe >= PROBE_EVERY_MS && bus::msSinceCpuByte() >= 12) {
        tProbe = now;
        if (!bus::probeA() && bus::msSinceCpuByte() >= 12) { noJumper(); break; }   // Relais abgefallen / JP1 gezogen
      }
      if (!alive) { failed("Interner Task haengt"); break; }
      static bool told = false;
      if (!blink) told = false;
      if (blink) {
        String why;
        if (!blinkExplained(&why)) { failed("Stoerungsblinken der Regelung ohne erkennbare Ursache"); break; }
        if (!told) notice::add(notice::HINWEIS, "Regelung blinkt: %s. ESP bleibt aktiv.", why.c_str());
        told = true;
      }
      if (!p.valid || now - p.tMs > 6000) { failed("Keine Schalterabfrage der Regelung mehr erkannt"); break; }
      if (now - tActiveStable > 600000) {   // 10 min stabil: Fehlerzähler zurücksetzen
        rtcBadResets = 0;
        faultCount = 0;
        tActiveStable = now;
      }
      break;
    case Mode::Locked:
      break;
  }
}
}  // namespace control
