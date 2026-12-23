#include "control.h"
#include <atomic>
#include "blink.h"
#include <Preferences.h>
#include "bus.h"
#include "codier.h"
#include "config.h"
#include "hw.h"
#include "log.h"
#include "speicher.h"
#include "matrix.h"
#include "notice.h"
#include "prog.h"
#include "texts.h"
#include "uebernahme.h"
#include "wwjetzt.h"
#include "esp_system.h"
#include "esp_timer.h"

namespace control {
static SemaphoreHandle_t stateMtx = xSemaphoreCreateRecursiveMutex();
Guard::Guard() { xSemaphoreTakeRecursive(stateMtx, portMAX_DELAY); }
Guard::~Guard() { xSemaphoreGiveRecursive(stateMtx); }

static Preferences prefs;
static Mode md = Mode::Boot;
static Level lvl = Level::Aus;
static String fault = "";
static uint32_t tMode = 0, tKick = 0, faultCount = 0, tActiveStable = 0;
static uint8_t readbackFails = 0;
static uint32_t lastHbCpu = 0, lastHbMatrix = 0, tHbCheck = 0, tProbe = 0, tRelay = 0;
static bool relayRequested = false;
static std::atomic<uint8_t> held{0};          // Update läuft: im Bypass bleiben
static uint32_t stalls = 0, kickGapMax = 0, guardMax = 0;
#ifdef TEST_HAENGER
static volatile uint32_t blockMs = 0;
void testBlock(uint32_t ms) { blockMs = ms; }
#endif
static constexpr uint32_t PROBE_EVERY_MS = 10000, NOJUMPER_RETRY_MS = 60000;

// Sollwerte
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
struct SwStore { uint8_t s[6]; uint8_t pumps; uint8_t valid; };
static SwStore sw = {};
static uint8_t zeitS[6] = {prog::KEIN_WERT, prog::KEIN_WERT, prog::KEIN_WERT, prog::KEIN_WERT, prog::KEIN_WERT, prog::KEIN_WERT};   // Abweichungen, nie gespeichert
static uint8_t sollS(int i) { return zeitS[i] != prog::KEIN_WERT ? zeitS[i] : sw.s[i]; }   // was der ESP der CPU zeigt
static wwjetzt::Lauf ww;                     // schreiben nur unter mux (kanalAnswer läuft im Bus-Task)
static uint8_t kMask = 0, kVal = 0, kProgAtSet = 0;
static volatile uint8_t baseKanal = 0;      // ESP-Programm bzw. Schaltuhr
static volatile bool baseValid = false, baseFromProg = false;

// Erkennung von Bedienungen am Original (für Hinweise)
static matrix::Panel lastPanel = {};
static bool lastUhrKanalKnown = false, lastCodier = false;
static uint8_t lastUhrKanal = 0;

// Boot-Schleifen-Zähler (überlebt Software-Resets, nicht Stromausfall)
// Unterspannung zählt nur als Fehler, wenn sie kurz nach dem Anziehen der Relais kommt (rtcTook): Beim Aus- und Einschalten der Anlage
// startet der ESP sonst an der sinkenden Spannung viele Male neu (18.12.2026: 19-mal) und bliebe danach dauerhaft gesperrt.
RTC_NOINIT_ATTR static uint32_t rtcMagic, rtcBadResets, rtcBrown, rtcTook;
static constexpr uint32_t MAGIC = 0x58344554;   // bei geändertem Aufbau hochzählen
static constexpr uint32_t TOOK_MS = 60000;      // so lange nach dem Anziehen gilt Unterspannung als Folge der Übernahme

// Störungsblinken an X4-19/20 (grün, rot meist im Gegentakt)
static bool blink = false, blinkRed = false;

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
  wwStop("der ESP steuert nicht mehr");
  rtcTook = 0;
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

// Regelung sendet nichts mehr, der ESP läuft aber noch (z. B. über USB versorgt): kein Fehler, nach dem Einschalten sofort wieder übernehmen.
// Im Betrieb kommt alle 1,7 s etwas; die Grenze beim Prüfimpuls ist niedriger, weil dort zusätzlich das Echo fehlt.
static constexpr uint32_t CPU_AUS_MS = 5000, CPU_AUS_ECHO_MS = 2500;
static void cpuOff() {
  fault = "Regelung sendet nicht (ausgeschaltet?)";
  goBypass();
  setMode(Mode::Bypass);
  notice::add(notice::HINWEIS, "Regelung sendet nicht mehr (ausgeschaltet?). Der ESP uebernimmt wieder, sobald sie laeuft.");
}

static void failed(const char *why) {
  fault = why;
  faultCount++;
  goBypass();
  setMode(faultCount >= 5 ? Mode::Locked : Mode::Bypass);
  notice::add(notice::FEHLER, "%s. Regelung arbeitet wie original (Bypass).%s", why,
              md == Mode::Locked ? " Nach mehreren Fehlern gesperrt: in den Einstellungen entsperren." : "");
}

// Hauptschleife stand: U6 kann die Relais schon abgeworfen haben. Nicht einfach weiterkicken (mit dem Haltestrom zögen evtl. nur
// einzelne wieder an, die CPU läse ein Gemisch aus Panel und ESP), sondern ganz in den Bypass und regulär neu übernehmen.
static void stalled(uint32_t gap) {
  stalls++;
  goBypass();
  setMode(Mode::Bypass);
  notice::add(notice::HINWEIS, "Programm stand kurz (laenger als 0,3 s). Relais vorsichtshalber abgeworfen, der ESP uebernimmt gleich neu.");
  LOGF("HAENGER %lu ms ohne Watchdog-Kick", (unsigned long)gap);
}

static int diagBack = -1;   // Stellung von S4 vor der Diagnose, -1 = keine Diagnose vom ESP aus
static void saveSw() {
  SwStore x = sw;
  if (diagBack >= 0) x.s[3] = diagBack;
  speicher::bytes(prefs, "sw", &x, sizeof(x));
}

void init() {
  prefs.begin("x4", false);
  uint8_t l = prefs.getUChar("level", 0);
  lvl = l <= 3 ? (Level)l : Level::Aus;
  hw::setRelayHold(prefs.getUChar("hold", cfgc::RELAY_HOLD_DEFAULT));
  if (prefs.getBytes("sw", &sw, sizeof(sw)) != sizeof(sw)) memset(&sw, 0, sizeof(sw));

  esp_reset_reason_t r = esp_reset_reason();
  bool bad = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT;
  bool brown = r == ESP_RST_BROWNOUT;
  if (rtcMagic != MAGIC || r == ESP_RST_POWERON) {
    rtcMagic = MAGIC;
    rtcBadResets = rtcBrown = rtcTook = 0;
  }
  bool brownTook = brown && rtcTook;
  rtcTook = 0;
  if (brown) rtcBrown++;
  if (bad || brownTook) rtcBadResets++;
  LOGF("START Reset-Grund %d, Fehler-Resets in Folge %lu, Steuerung %s, Halten %u %%", (int)r,
       (unsigned long)rtcBadResets, levelName(lvl), hw::relayHold());
  md = Mode::Boot;
  tMode = millis();
  if (bad) notice::add(notice::FEHLER, "ESP wurde nach einem Fehler neu gestartet (Grund %d).", (int)r);
  if (brownTook) notice::add(notice::FEHLER, "Versorgungsspannung kurz nach der Uebernahme eingebrochen.");
  else if (brown) notice::add(notice::HINWEIS, "Neustart nach Unterspannung (%lu-mal), z. B. beim Aus- und Einschalten der Anlage.", (unsigned long)rtcBrown);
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
bool rotBlinkt() { return blinkRed; }

void setLevel(Level l) {
  if (l == lvl) return;
  LOGF("EINST Steuerung %s -> %s", levelName(lvl), levelName(l));
  if (!espSwitches() && (l == Level::Voll || l == Level::Schalter)) {   // nahtlos: mit den Stellungen am Panel beginnen
    matrix::Panel p = matrix::get();
    SwStore x = sw;
    if (uebernahme::vomPanel(p.valid, p.tMs, millis(), p.s, p.pumps, x.s, &x.pumps)) {
      diagBack = -1;
      x.valid = 1;   // uebernommen: startArming() darf das nicht noch einmal mit dem Panel ueberschreiben
      portENTER_CRITICAL(&mux);
      sw = x;
      portEXIT_CRITICAL(&mux);
      saveSw();   // vor dem Umschalten, die Reihenfolge bleibt: Nach einem Neustart dazwischen gelten nie alte Werte
      for (int i = 0; i < 6; i++) LOGF("SOLL vom Panel: %s = %s", texts::switchName(i), texts::switchValue(i, x.s[i]).c_str());
    } else if (!sw.valid && md == Mode::Active) {   // ohne Sollwerte bekaeme die CPU lauter Nullen
      notice::add(notice::HINWEIS, "Nicht umgestellt: Panel nicht lesbar oder auf Diagnose, und im ESP sind noch keine Einstellwerte gespeichert.");
      return;
    } else if (!sw.valid) notice::add(notice::HINWEIS, "Knoepfe am Panel nicht lesbar oder auf Diagnose: Der ESP uebernimmt erst, wenn S4 auf einer normalen Stellung steht.");
    else notice::add(notice::HINWEIS, "Knoepfe am Panel nicht lesbar oder auf Diagnose: Es gelten die zuletzt im ESP gespeicherten Einstellwerte. Bitte pruefen.");
  }
  lvl = l;
  speicher::uchar(prefs, "level", (uint8_t)l);
}

void setRelayHold(uint8_t pct) {
  hw::setRelayHold(pct);
  speicher::uchar(prefs, "hold", hw::relayHold());
  LOGF("EINST Relais halten %u %%", hw::relayHold());
}

void unlock() {
  rtcBadResets = 0;
  faultCount = 0;
  fault = "";
  if (md == Mode::Locked) setMode(Mode::Bypass);
}

void forceBypass(const char *why) {
  Guard g;   // auch aus dem OTA-Callback
  LOGF("BYPASS erzwungen: %s", why);
  goBypass();
  if (md != Mode::Locked && md != Mode::Boot) setMode(Mode::Bypass);
}

void holdBypass(Halter wer, bool on) {
  if (on) held |= wer;
  else held &= (uint8_t)~wer;
}
Health health() { return {(uint32_t)esp_reset_reason(), rtcBadResets, stalls, kickGapMax, guardMax}; }
void guardGewartet(uint32_t us) {
  if (us > guardMax) guardMax = us;
}

// ---------- Sollwerte ----------
bool setSwitch(uint8_t idx, uint8_t code) {
  if (idx > 5 || !espSwitches()) return false;
  code &= 0x0F;
  bool diag = idx == 3 && code >= 6;
  if (diag) wwStop("Diagnose eingeschaltet");
  if (diag && diagBack < 0) diagBack = sw.s[3] < 6 ? sw.s[3] : 0;
  if (idx == 3 && !diag) diagBack = -1;
  portENTER_CRITICAL(&mux);
  sw.s[idx] = code;
  portEXIT_CRITICAL(&mux);
  if (!diag) saveSw();
  LOGF("SOLL %s = %s", texts::switchName(idx), texts::switchValue(idx, code).c_str());
  return true;
}

bool diagnoseAktiv() { return diagBack >= 0; }
void endDiagnose() {
  if (diagBack < 0) return;
  portENTER_CRITICAL(&mux);
  sw.s[3] = diagBack;
  portEXIT_CRITICAL(&mux);
  LOGF("DIAGNOSE beendet, %s = %s", texts::switchName(3), texts::switchValue(3, diagBack).c_str());
  diagBack = -1;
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
  bool wwWarAus = (kMask & ~kVal & wwjetzt::KANAL_WW) != 0;   // die Seite schickt bestehende Vorgaben immer mit
  if ((mask & ~value & wwjetzt::KANAL_WW) && !wwWarAus) wwStop("Warmwasser von Hand ausgeschaltet");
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
  bool ok = baseValid, w = ww.an;
  portEXIT_CRITICAL(&mux);
  if (!ok) return false;
  *out = (b & ~m) | (v & m);
  if (w) *out = wwjetzt::kanal(*out);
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
  static bool noTime = false;
  if (fromProg && noTime) {
    noTime = false;
    notice::add(notice::HINWEIS, "Uhrzeit wieder da: Es gelten die Zeitprogramme des ESP.");
  } else if (!fromProg && !noTime && md == Mode::Active && espKanaele() && esp_timer_get_time() > 120000000LL) {   // 2 min für NTP/RTC
    noTime = true;
    notice::add(notice::FEHLER, "ESP hat keine Uhrzeit (kein Internet?). Bis dahin gelten die Zeiten der Schaltuhr.");
  }
  if (ended) LOGF("SCHALTPUNKT Programm -> Handvorgabe Kanal %02X beendet", ended);
}

// Abweichende Einstellwerte nach Wochenplan; sw (der Grundwert) bleibt, wie er ist
static void updateAbweichung() {
  uint8_t neu[6], alt[6];
  prog::abweichend(neu);
  portENTER_CRITICAL(&mux);
  memcpy(alt, zeitS, 6);
  memcpy(zeitS, neu, 6);
  portEXIT_CRITICAL(&mux);
  if (!espSwitches()) return;
  for (int i = 0; i < 6; i++)
    if (neu[i] != alt[i]) LOGF("ABWEICHUNG %s: %s = %s", neu[i] != prog::KEIN_WERT ? "gilt" : "vorbei", texts::switchName(i), texts::switchValue(i, sollS(i)).c_str());
}

// ---------- Warmwasser jetzt aufheizen ----------
static uint8_t wwZiel(const matrix::Panel &p) {   // Stellung von S3; schaltet nur eine Abweichung das Warmwasser aus, gilt der Grundwert
  if (!espSwitches()) return p.s[2];
  return sollS(2) ? sollS(2) : sw.s[2];
}
static void wwSchalter(uint8_t s[6], const matrix::Panel &p) {   // unter mux
  if (!ww.an) return;
  s[2] = ww.s3(wwZiel(p));
  s[3] = wwjetzt::S4_NUR_WW;
}
static int wwSoll2(uint8_t code) {   // halbe °C; -1 ohne bekannte Codierung (23 verschiebt die Skala um 20 °C)
  uint8_t c[4];
  return code && codier::aktuell(c) ? 2 * ((c[3] & 8 ? 50 : 30) + 2 * code) : -1;
}
static int wwIst2() {
  uint8_t v;
  return bus::cpuValue(0x35, &v) && v != 0xFF ? v : -1;
}

bool wwStart(String *why) {
  matrix::Panel p = matrix::get();
  uint8_t code = wwZiel(p);
  int ist = wwIst2(), soll = wwSoll2(code);
  if (md != Mode::Active) *why = "Geht nur, wenn der ESP steuert (Einstellungen)";
  else if ((espSwitches() ? sw.s[3] : p.s[3]) >= 6) *why = "Erst die Diagnose beenden (S4)";
  else if (!code) *why = "Warmwasser (S3) steht auf aus";
  else if (ist >= 0 && soll >= 0 && ist >= soll) *why = "Der Speicher ist schon warm genug (" + String(ist / 2) + " °C, eingestellt " + String(soll / 2) + " °C)";
  else {
    if (ww.an) return true;
    portENTER_CRITICAL(&mux);
    ww.start(millis());
    portEXIT_CRITICAL(&mux);
    LOGF("WARMWASSER JETZT: %s", texts::switchValue(2, code).c_str());
    return true;
  }
  return false;
}

void wwStop(const char *why) {
  if (!ww.an) return;
  portENTER_CRITICAL(&mux);
  ww.an = false;
  portEXIT_CRITICAL(&mux);
  notice::add(notice::HINWEIS, "Warmwasser-Aufheizen beendet: %s.", why);
}

static void updateWw() {
  if (!ww.an) return;
  matrix::Panel p = matrix::get();
  uint8_t code = wwZiel(p), rel = 0;
  if (!code) return wwStop("Warmwasser (S3) steht auf aus");
  if (!espSwitches() && p.s[3] >= 6) return wwStop("Diagnose am Panel eingeschaltet");
  bool laedt = (bus::cpuValue(0x25, &rel) && (rel & 0x04)) || (hw::ledRed() && !blink);
  int ist = wwIst2(), soll = wwSoll2(code);
  portENTER_CRITICAL(&mux);
  wwjetzt::Ende e = ww.schritt(millis(), ist, soll, laedt);
  portEXIT_CRITICAL(&mux);
  switch (e) {
    case wwjetzt::Ende::Nein: break;
    case wwjetzt::Ende::Erreicht: LOGF("WARMWASSER JETZT fertig: %d °C", ist / 2); break;
    case wwjetzt::Ende::Fertig: LOGF("WARMWASSER JETZT fertig: Regelung hat die Ladung beendet"); break;
    case wwjetzt::Ende::StartetNicht: notice::add(notice::HINWEIS, "Warmwasser-Aufheizen beendet: Die Regelung hat in 10 min nicht begonnen (Speicher schon warm genug?)."); break;
    case wwjetzt::Ende::Zeit: notice::add(notice::HINWEIS, "Warmwasser-Aufheizen nach 2 Stunden beendet, die eingestellte Temperatur ist nicht erreicht."); break;
  }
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
  memcpy(e.zeitS, zeitS, 6);
  e.espPumps = sw.pumps;
  for (int i = 0; i < 6; i++) e.s[i] = (act && espSw) ? sollS(i) : p.s[i];
  e.pumps = (act && espSw) ? sw.pumps : p.pumps;
  if (act) wwSchalter(e.s, p);
  e.wwJetzt = act && ww.an;
  e.wwCode = wwZiel(p);
  uint8_t m = baseFromProg ? kMask : 0;
  e.kanal = act ? (uint8_t)((baseKanal & ~m) | (kVal & m)) : u;
  if (e.wwJetzt) e.kanal = wwjetzt::kanal(e.kanal);
  e.ovKanalMask = m;
  e.ovKanalWert = kVal & m;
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
                    texts::switchName(i), texts::switchValue(i, p.s[i]).c_str(), texts::switchValue(i, sollS(i)).c_str());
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
    notice::add(notice::HINWEIS, "Codierebene an der Schaltuhr geoeffnet: Die Regelung arbeitet so lange wie original, der ESP uebernimmt danach wieder.");
  lastCodier = codier;
}

// ---------- Sicherheitsprüfungen ----------
static uint32_t tDiag = 0;   // zuletzt Diagnosestellung an der CPU (0 = nie)

static void watchLeds() {
  static BlinkDetector det;
  if (effective().s[3] >= 6) tDiag = millis() ? millis() : 1;
  if (det.feed(hw::ledGreen(), hw::ledRed(), millis())) LOGF("LED gruen=%d rot=%d", det.green.level, det.red.level);
  if (det.on != blink) LOGF("LED Blinken %s", det.on ? "erkannt" : "vorbei");
  blink = det.on;
  blinkRed = det.redOn;
}

// Codierebene an der Schaltuhr offen (0F 7F -> 84) oder gerade geschlossen. Die CPU liest danach die neuen Werte je zweimal von der Uhr; im
// ESP-Betrieb käme die erste Antwort aus dem Zwischenspeicher, also noch mit dem alten Wert -> so lange Bypass.
static uint32_t tClockCod = 0;
static bool clockCoding() {
  uint8_t v;
  uint32_t now = millis();
  if (bus::uhrValue(0x7F, &v) && (v & 0x04) && bus::uhrAgeMs(0x7F) < 10000) tClockCod = now ? now : 1;
  if (tClockCod && now - tClockCod > 30000) tClockCod = 0;
  return tClockCod != 0;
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
  // Nach dem Ende der Diagnose blinkt die Regelung noch kurz weiter
  if (tDiag && millis() - tDiag < 15000) { *why = "S4 stand gerade auf Diagnose"; return true; }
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
  if (clockCoding()) return false;
  if (espSwitches() && !sw.valid && p.s[3] >= 6) return false;   // erste Uebernahme nie aus der Diagnose, sie bliebe gespeichert
  String why;
  return !blink || blinkExplained(&why);
}

static void kick() {
  // Ab dem Vorbereiten die Zielwerte (ESP- bzw. Panelwerte je Level) in die 595 – genau das sieht die CPU nach dem Umschalten
  matrix::Panel p = matrix::get();
  bool espSw = espSwitches();
  uint8_t s[6], pumps;
  portENTER_CRITICAL(&mux);
  for (int i = 0; i < 6; i++) s[i] = espSw ? sollS(i) : p.s[i];
  pumps = espSw ? sw.pumps : p.pumps;
  wwSchalter(s, p);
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
#ifdef TEST_HAENGER
  if (blockMs) {
    uint32_t b = blockMs;
    blockMs = 0;
    vTaskDelay(pdMS_TO_TICKS(b));
  }
#endif
  uint32_t now = millis();
  hw::relayTick();
  watchLeds();
  updateBase();
  updateAbweichung();
  updateWw();
  matrix::Panel p = matrix::get();
  watchOriginal(p);
  bool alive = tasksAlive();
  bool on = lvl != Level::Aus;
  if (relayRequested) {   // Relais an: Abstand der Kicks überwachen
    uint32_t gap = now - tKick;
    if (gap > kickGapMax) kickGapMax = gap;
    if (gap > cfgc::STALL_MS) stalled(gap);
  }
  if ((md == Mode::Arming || md == Mode::Active) && now - tKick >= cfgc::KICK_MS) {
    tKick = now;
    kick();   // kann failed() auslösen
  }
  now = millis();   // stalled()/failed() haben evtl. tMode neu gesetzt: now darf nicht älter sein
  static bool counted = false;
  if (!counted && now > 600000) {   // 10 min ohne Absturz, egal in welcher Betriebsart: keine Neustart-Schleife
    counted = true;
    rtcBadResets = 0;
  }

  switch (md) {
    case Mode::Boot:
      if (now - tMode >= cfgc::BOOT_BYPASS_MS) setMode(Mode::Bypass);
      break;
    case Mode::Bypass:
      if (on && !held && now - tMode >= 5000 && readyForTakeover()) startArming();
      break;
    case Mode::Arming:
      // 595 laufen schon mit den Zielwerten (/OE frei); Relais erst kurz nach einem Matrix-Burst und in einer Buspause
      if (!on || held || !readyForTakeover()) { goBypass(); setMode(Mode::Bypass); break; }
      if (!relayRequested) {
        uint32_t sinceRow = matrix::msSinceRowEdge();
        bool quietA = (esp_timer_get_time() - hw::lastEchoUs()) > 3000;   // Uhrantwort (im Bypass an IO48) vorbei
        if (now - tMode >= 300 && sinceRow >= 3 && sinceRow <= 40 && bus::msSinceCpuByte() >= 12 && quietA) {
          rtcTook = 1;
          hw::relayOn();
          relayRequested = true;
          tRelay = now;
        } else if (now - tMode > 10000) {
          failed("Keine Luecke zum Umschalten gefunden");
        }
      } else if (now - tRelay >= 10) {
        // Relais angesteuert: zieht K5 wirklich (JP1 steckt)? Erst dann antworten und weiterreichen.
        bus::Probe pr = bus::probeA();
        if (pr == bus::Probe::Ok) {
          if (md == Mode::Arming && (fault.startsWith("JP1") || fault.startsWith("Regelung sendet"))) fault = "";   // Jumper wieder da: kein Fehler mehr
          bus::setActive(true);
          tActiveStable = now;
          tProbe = now;
          setMode(Mode::Active);
          notice::add(notice::HINWEIS, "ESP steuert jetzt: %s.", levelName(lvl));
        } else if (pr == bus::Probe::NoEcho) {
          noJumper();
        } else if (now - tRelay > 200) {   // Busy: gleich noch einmal, aber nicht ewig ohne Antworten an die CPU
          LOGF("PRUEFIMPULS keine Luecke gefunden, neuer Versuch in 5 s");
          goBypass();
          setMode(Mode::Bypass);
        }
      }
      break;
    case Mode::NoJumper:
      if (!on) { setMode(Mode::Bypass); break; }
      if (!held && now - tMode >= NOJUMPER_RETRY_MS && readyForTakeover()) startArming();   // für die Regelung unsichtbar
      break;
    case Mode::Active:
      if (!on) {
        goBypass();
        setMode(Mode::Bypass);
        notice::add(notice::HINWEIS, "Steuerung durch den ESP ausgeschaltet: Regelung arbeitet wie original.");
        break;
      }
      if (clockCoding()) {
        LOGF("BYPASS: Codierebene an der Schaltuhr offen");
        goBypass();
        setMode(Mode::Bypass);
        break;
      }
      if (bus::msSinceCpuByte() > CPU_AUS_MS) { cpuOff(); break; }
      if (now - tProbe >= PROBE_EVERY_MS && bus::msSinceCpuByte() >= 12) {
        tProbe = now;
        bus::Probe pr = bus::probeA();
        if (pr == bus::Probe::Busy) tProbe = now - PROBE_EVERY_MS + 500;   // CPU-Abfrage dazwischen: in 0,5 s wieder
        if (pr == bus::Probe::NoEcho) {
          // Ein einzelner Fehlschlag kann eine Störung sein: nach 50 ms einmal wiederholen. Bei gezogenem JP1 fehlt das
          // Echo jedes Mal, die Erkennung verzögert sich dadurch nur um ≈ 50 ms.
          vTaskDelay(pdMS_TO_TICKS(50));
          pr = bus::probeA();
          if (pr == bus::Probe::NoEcho) {
            if (bus::msSinceCpuByte() > CPU_AUS_ECHO_MS) cpuOff();
            else noJumper();
            break;
          }   // Relais abgefallen / JP1 gezogen
          if (pr == bus::Probe::Busy) tProbe = now - PROBE_EVERY_MS + 500;   // noch offen
          else LOGF("PRUEFIMPULS Wiederholung erfolgreich");
        }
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
      // Vorzeichenbehaftet: die Matrix-Task kann nach der Aufnahme von now einen Burst melden (p.tMs > now)
      if (!p.valid || (int32_t)(now - p.tMs) > 6000) { failed("Keine Schalterabfrage der Regelung mehr erkannt"); break; }
      if (rtcTook && now - tRelay > TOOK_MS) rtcTook = rtcBrown = 0;
      if (now - tActiveStable > 600000) {   // 10 min stabil: Fehlerzähler zurücksetzen
        rtcBadResets = 0;
        faultCount = 0;
        tActiveStable = now;
      }
      break;
    case Mode::Locked:
      if (on && now - tMode >= cfgc::LOCK_RETRY_MS) {
        notice::add(notice::HINWEIS, "Sperre nach 6 Stunden aufgehoben, der ESP versucht die Uebernahme noch einmal.");
        unlock();
      }
      break;
  }
}
}  // namespace control
