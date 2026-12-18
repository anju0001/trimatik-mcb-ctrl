#include "net.h"
#include <ArduinoOTA.h>
#include <WebServer.h>
#include <WiFi.h>
#include "esp_app_desc.h"
#include "bus.h"
#include "config.h"
#include "codier.h"
#include "control.h"
#include "hist.h"
#include "hw.h"
#include "log.h"
#include "matrix.h"
#include "learn.h"
#include "notice.h"
#include "prog.h"
#include "rtc.h"
#include "temp.h"
#include "texts.h"
#include "web_ui.h"   // erzeugt von web/build_web.py
#if __has_include("secrets.h")
#include "secrets.h"
#else
#warning "include/secrets.h fehlt (Vorlage secrets.h.example): ohne WLAN gebaut"
#endif

namespace net {
static WebServer server(80);
static volatile bool wifiUp = false;

// Befehle nur per POST und nur von der eigenen Seite: Sonst könnte jede fremde Webseite im Browser eines Bewohners die Heizung verstellen.
// Host prüfen hält auch fremde Namen ab, die auf die Adresse des Boards zeigen (DNS-Rebinding). curl ohne Origin geht weiter.
static bool ownSite() {
  String host = server.hostHeader(), origin = server.header("Origin");
  String name = host.substring(0, host.indexOf(':') < 0 ? host.length() : host.indexOf(':'));
  name.toLowerCase();
  IPAddress ip;
  bool ok = (ip.fromString(name) || name == "trimatik-x4" || name.startsWith("trimatik-x4.")) && (!origin.length() || origin == "http://" + host);
  if (!ok) server.send(403, "text/plain; charset=utf-8", "Nur von der Seite des Boards aus moeglich (IP-Adresse oder trimatik-x4)");
  return ok;
}
static bool postOnly() {
  if (server.method() == HTTP_POST) return ownSite();
  server.send(405, "text/plain; charset=utf-8", "Nur per POST");
  return false;
}

static String hex2(uint8_t v) {
  char b[3];
  snprintf(b, sizeof(b), "%02X", v);
  return b;
}

static String jstr(const String &v) {
  String o = "\"";
  for (char c : v) {
    if (c == '"' || c == '\\') o += '\\';
    o += c;
  }
  return o + "\"";
}

static String statusJson() {
  control::Guard g;
  matrix::Panel p = matrix::get();
  control::Effective e = control::effective();
  bus::Stats s = bus::stats();
  String j = "{";
  j += "\"modus\":" + jstr(control::modeName(control::mode()));
  j += ",\"steuerung\":" + String((int)control::level()) + ",\"steuerung_text\":" + jstr(control::levelName(control::level()));
  j += ",\"fehler\":" + jstr(control::lastFault());
  j += ",\"meldungen_offen\":" + String(notice::unacked()) + ",\"meldung_fehler\":" + String(notice::unackedError() ? "true" : "false");
  j += ",\"relais\":" + String(hw::relayIsOn() ? "true" : "false") + ",\"halten\":" + String(hw::relayHold());
  j += ",\"zeit\":" + jstr(prog::nowText()) + ",\"progmodus\":" + jstr(prog::mode() == prog::Mode::Original ? "Original" : "Erweitert");
  j += ",\"panel\":{\"gueltig\":" + String(p.valid ? "true" : "false") + ",\"s\":[";
  for (int i = 0; i < 6; i++) j += String(i ? "," : "") + p.s[i];
  j += "],\"pumpen\":" + String(p.pumps) + ",\"bursts\":" + String(p.bursts) + "}";
  {
    matrix::Diag d = matrix::diag();
    auto arr = [](const uint32_t *a, int n) {
      String o = "[";
      for (int i = 0; i < n; i++) o += String(i ? "," : "") + a[i];
      return o + "]";
    };
    j += ",\"panel_diag\":{\"flanken\":" + arr(d.isr, 4) + ",\"verpasst\":" + arr(d.missed, 4) + ",\"gewechselt\":" + arr(d.changed, 4) +
         ",\"zu_spaet\":" + arr(d.late, 4) + ",\"komplett\":" + arr(d.complete, 2) + ",\"ok\":" + arr(d.ok, 2) +
         ",\"ungleich\":" + arr(d.mismatch, 2) + ",\"unvollstaendig\":" + arr(d.incomplete, 2) +
         ",\"weckzeit_max_us\":" + String(d.wakeMaxUs) + ",\"weckzeit_spaet\":" + String(d.wakeLate) +
         ",\"x4_16_abstand_max_ms\":" + String(d.r16GapMaxMs) + ",\"uebernahme_abstand_max_ms\":" + String(d.pubGapMaxMs) +
         ",\"luecken\":" + String(d.gaps) + "}";
  }
  j += ",\"cpu_sieht\":{\"s\":[";
  for (int i = 0; i < 6; i++) j += String(i ? "," : "") + e.s[i];
  j += "],\"text\":[";
  for (int i = 0; i < 6; i++) j += String(i ? "," : "") + jstr(texts::switchValue(i, e.s[i]));
  j += "],\"pumpen\":" + String(e.pumps) + ",\"kanal\":\"" + hex2(e.kanal) + "\",\"kanal_text\":" + jstr(texts::kanalText(e.kanal)) +
       ",\"kanal_quelle\":" + jstr(e.kanalFromProg ? "ESP-Programm" : "Schaltuhr") + ",\"hand_kanal\":\"" + hex2(e.ovKanalMask) + "\"}";
  j += ",\"esp_soll\":{\"s\":[";
  for (int i = 0; i < 6; i++) j += String(i ? "," : "") + e.espS[i];
  j += "],\"pumpen\":" + String(e.espPumps) + "}";
  j += ",\"uhr\":{";
  bool first = true;
  for (int a : {0x7F, 0x45, 0x64, 0x65, 0x66, 0x67}) {
    uint8_t v;
    if (!bus::uhrValue(a, &v)) continue;
    j += String(first ? "" : ",") + "\"" + hex2(a) + "\":\"" + hex2(v) + "\"";
    first = false;
  }
  j += "},\"cpu\":{";
  first = true;
  for (int a = 0x20; a <= 0x6F; a++) {
    uint8_t v;
    if (!bus::cpuValue(a, &v)) continue;
    j += String(first ? "" : ",") + "\"" + hex2(a) + "\":\"" + hex2(v) + "\"";
    first = false;
  }
  j += "},\"led\":{\"gruen\":" + String(hw::ledGreen()) + ",\"rot\":" + String(hw::ledRed()) +
       ",\"stoerung\":" + String(control::stoerungBlinkt() ? "true" : "false") +
       ",\"rot_blinkt\":" + String(control::rotBlinkt() ? "true" : "false") + "}";
  j += ",\"bus\":{\"cpu_bytes\":" + String(s.cpuBytes) + ",\"uhr_bytes\":" + String(s.uhrBytes) +
       ",\"cpu_fehler\":" + String(s.cpuErr) + ",\"uhr_fehler\":" + String(s.uhrErr) +
       ",\"cpu_still_ms\":" + String(bus::msSinceCpuByte()) + ",\"antworten\":" + String(s.answers) + ",\"unbeantwortet\":" + String(s.unanswered) +
       ",\"echo_flanken\":" + String(hw::echoEdges()) + ",\"abstand_nach_7F_ms\":" + String(s.gap7F) +
       ",\"angenommen\":" + String(s.accepted) + ",\"ignoriert\":" + String(s.ignored) +
       ",\"antwortzeit_us\":{\"anzahl\":" + String(s.latCount) + ",\"min\":" + String(s.latMinUs) + ",\"mittel\":" +
       String(s.latAvgUs) + ",\"max\":" + String(s.latMaxUs) + ",\"ueber_600\":" + String(s.latOver) +
       ",\"ohne_flanke\":" + String(s.latNoEdge) + ",\"verworfen\":" + String(s.lateDrop) + "},\"bytes_verworfen\":" + String(s.badBytes) + ",\"pruefimpulse\":" + String(s.probes) +
       ",\"pruefimpuls_auffaellig\":" + String(s.probeSuspect) + ",\"pruefimpuls_fehl\":[" + String(s.probeFail[0]) + "," +
       String(s.probeFail[1]) + "," + String(s.probeFail[2]) + "]}";
  {
    temp::Sensor ts[temp::MAX];
    int tn = temp::list(ts);
    j += ",\"temperaturen\":[";
    for (int i = 0; i < tn; i++)
      j += String(i ? "," : "") + "{\"rom\":\"" + ts[i].rom + "\",\"rolle\":\"" + ts[i].role + "\",\"c\":" +
           (isnan(ts[i].c) ? String("null") : String(ts[i].c, 2)) + ",\"fehler\":" + String(ts[i].errors) + "}";
    j += "]";
  }
  {
    control::Health h = control::health();
    char sha[12] = "";
    esp_app_get_elf_sha256(sha, 9);
    j += ",\"system\":{\"build\":\"" + String(sha) + "\",\"reset_grund\":" + String(h.resetReason) + ",\"fehler_resets\":" + String(h.badResets) +
         ",\"haenger\":" + String(h.stalls) + ",\"kick_abstand_max_ms\":" + String(h.kickGapMaxMs) + ",\"heap_frei\":" +
         String(ESP.getFreeHeap()) + ",\"heap_min\":" + String(ESP.getMinFreeHeap()) + ",\"heap_block\":" + String(ESP.getMaxAllocHeap()) + "}";
  }
  j += ",\"rtc\":" + jstr(rtc::state() == rtc::State::Ok ? "ok" : rtc::state() == rtc::State::Invalid ? "ungueltig" : "keine");
  j += ",\"uptime_s\":" + String(millis() / 1000) + ",\"rssi\":" + String(WiFi.RSSI()) + "}";
  return j;
}

static void sendJson(const String &j) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}
static void handleStatus() { sendJson(statusJson()); }

static void handleUi() {
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "text/html; charset=utf-8", (const char *)WEB_UI_GZ, WEB_UI_GZ_LEN);
}

static void handleHistory() { sendJson(hist::json(server.arg("bereich") == "7d")); }

// /codierung zeigt, /codierung?sichern=1 sichert den aktuellen Stand im ESP (kein Schreiben zur Regelung)
static void handleCodier() {
  if (server.hasArg("sichern") && !postOnly()) return;
  String j;
  bool ok = true;
  {
    control::Guard g;
    if (server.hasArg("sichern")) ok = codier::backup();
    j = codier::json();
  }
  if (!ok) server.send(409, "text/plain; charset=utf-8", "Codierung noch nicht vollständig empfangen");
  else sendJson(j);
}

static void handlePanelTrace() {
  server.send(200, "text/plain; charset=utf-8", matrix::trace(server.hasArg("frozen")));
}

static void handleLog() {
  uint32_t since = server.hasArg("seit") ? server.arg("seit").toInt() : 0, last = 0;
  String t = logbuf::dump(since, &last);
  server.sendHeader("X-Log-Last", String(last));
  server.send(200, "text/plain; charset=utf-8", t);
}

static String progJson(const prog::Program &p) {
  String j = "[";
  for (int d = 0; d < 7; d++) {
    j += String(d ? "," : "") + "[";
    bool first = true;
    for (const prog::Window &w : p.day[d].w) {
      if (w.on == w.off) continue;
      char b[24];
      snprintf(b, sizeof(b), "\"%02u:%02u-%02u:%02u\"", w.on / 60, w.on % 60, w.off / 60, w.off % 60);
      j += String(first ? "" : ",") + b;
      first = false;
    }
    j += "]";
  }
  return j + "]";
}

// Gelernte Schaltuhr-Programme und ESP-Programme (je Kanal 7 Tage Mo..So, Zeiträume)
// POST /experte: passwort=… -> Token (10 min) | neu=…&alt=… -> Passwort setzen | ende=1
static void handleExpert() {
  if (!postOnly()) return;
  String err, t;
  {
    control::Guard g;
    if (server.hasArg("neu")) err = codier::setPassword(server.arg("neu"), server.arg("alt"));
    else if (server.hasArg("ende")) codier::logout();
    else err = codier::login(server.arg("passwort"), &t);
  }
  if (err.length()) server.send(403, "text/plain; charset=utf-8", err);
  else sendJson("{\"token\":\"" + t + "\",\"gueltig_s\":600}");
}

// POST /codieren: token, werte = 8 Hex-Zeichen (Byte 64 65 66 67). Fortschritt über /codierung
static void handleCodierWrite() {
  if (!postOnly()) return;
  String err, j;
  {
    control::Guard g;
    err = codier::write(server.arg("token"), server.arg("werte"));
    j = codier::json();
  }
  if (err.length()) server.send(409, "text/plain; charset=utf-8", err);
  else sendJson(j);
}

static String learnJson() {
  control::Guard g;
  String j = "{\"progmodus\":" + jstr(prog::mode() == prog::Mode::Original ? "Original" : "Erweitert") + ",\"vollstaendig\":" + String(learn::complete() ? "true" : "false") + ",\"tage\":[";
  for (int d = 0; d < 7; d++) {
    learn::DayStatus s = learn::day(d);
    j += String(d ? "," : "") + "{\"bekannt\":" + String(s.known ? "true" : "false") + ",\"unklar\":" +
         String(s.unclear ? "true" : "false") + ",\"abweichend\":" + String(s.differs ? "true" : "false") +
         ",\"bestaetigt\":" + String(s.confirmed) + "}";
  }
  j += "],\"gelernt\":[";
  for (int c = 0; c < prog::CHANNELS; c++) j += String(c ? "," : "") + progJson(learn::learned(c));
  j += "],\"esp\":[";
  for (int c = 0; c < prog::CHANNELS; c++) j += String(c ? "," : "") + progJson(prog::get(c));
  return j + "]}";
}
static void handleLearn() { sendJson(learnJson()); }

static void handleNotices() {
  if ((server.hasArg("quittieren") || server.hasArg("loeschen")) && !postOnly()) return;
  if (server.hasArg("quittieren")) notice::ack(server.arg("quittieren").toInt());   // 0 = alle
  if (server.hasArg("loeschen")) notice::remove(server.arg("loeschen").toInt());   // nur quittierte, 0 = alle quittierten
  static notice::Entry list[24];
  int n = notice::list(list, 24);
  String j = "[";
  for (int i = 0; i < n; i++) {
    const notice::Entry &e = list[i];
    j += String(i ? "," : "") + "{\"id\":" + String(e.id) + ",\"zeit\":" + jstr(e.when) + ",\"ms\":" + String(e.ms) +
         ",\"art\":" + jstr(e.level == notice::FEHLER ? "Fehler" : "Hinweis") + ",\"quittiert\":" +
         String(e.acked ? "true" : "false") + ",\"anzahl\":" + String(e.count) + ",\"text\":" + jstr(e.text) + "}";
  }
  sendJson(j + "]");
}

// Vorläufig für die Tests am Dummy:
//   /set?steuerung=0..3 (aus, voll, kanaele, schalter)  /set?halten=60  /set?bypass=1  /set?entsperren=1
//   /set?s4=3  /set?pumpen=02  /set?kanal_maske=44&kanal=00  /set?frei=kanal
//   /set?prog=2&tage=1234567&zeiten=05:30-07:00,17:00-21:00   /set?progmodus=original|erweitert
//   /set?lernen=uebernehmen|zuruecksetzen
//   /set?vorlauf=28FF...&ruecklauf=28FF...  (ROM-Adresse aus /status.json "temperaturen", leer = Zuordnung löschen)
// Ganze Zahl im erlaubten Bereich; alles andere (negativ, Text, leer) ablehnen
static bool numArg(const String &k, int base, long lo, long hi, long *out) {
  String v = server.arg(k);
  if (!v.length() || !isxdigit((unsigned char)v[0])) return false;
  char *end;
  *out = strtol(v.c_str(), &end, base);
  return *end == 0 && *out >= lo && *out <= hi;
}

static String applySet() {
  control::Guard g;
  String err;
  long v = 0;
  if (server.hasArg("steuerung")) {
    if (numArg("steuerung", 10, 0, 3, &v)) control::setLevel((control::Level)v);
    else err = "steuerung: 0 bis 3";
  }
  for (const char *r : {"vorlauf", "ruecklauf"})
    if (server.hasArg(r) && !temp::assign(r, server.arg(r))) err = "Fuehler: ROM-Adresse mit 16 Hex-Zeichen";
  if (server.hasArg("halten")) {
    if (numArg("halten", 10, cfgc::RELAY_HOLD_MIN, 100, &v)) control::setRelayHold(v);
    else err = "halten: " + String(cfgc::RELAY_HOLD_MIN) + " bis 100";
  }
  if (server.hasArg("entsperren")) control::unlock();
  if (server.hasArg("bypass")) control::forceBypass("Web");
  for (int i = 0; i < 6; i++) {
    String k = "s" + String(i + 1);
    if (!server.hasArg(k)) continue;
    if (!numArg(k, 10, 0, 15, &v)) {
      err = k + ": 0 bis 15";
      continue;
    }
    if (i == 3 && v >= 6 && control::espSwitches() && !codier::freigabe(server.arg("token"))) {
      err = "Diagnosestellungen nur im Expertenmodus";
      continue;
    }
    if (!control::setSwitch(i, v)) err = "Schalter werden nicht vom ESP gesteuert";
  }
  if (server.hasArg("pumpen")) {
    if (!numArg("pumpen", 16, 0, 6, &v) || (v & 1)) err = "pumpen: 00, 02, 04 oder 06";
    else if (!control::setPumps(v)) err = "Schalter werden nicht vom ESP gesteuert";
  }
  if (server.hasArg("kanal_maske")) {
    long w = 0;
    // je Kanal gehören zwei Bits zusammen (0x11, 0x22, 0x44, 0x88)
    if (!numArg("kanal_maske", 16, 0x11, 0xFF, &v) || !numArg("kanal", 16, 0, 0xFF, &w) || (v >> 4) != (v & 15) || ((v & w) >> 4) != (v & w & 15))
      err = "kanal_maske/kanal: Bitpaare 11, 22, 44, 88";
    else if (!control::setKanal(v, w)) err = "Kanaele werden nicht vom ESP gesteuert";
  }
  if (server.hasArg("frei") && server.arg("frei") == "kanal") control::clearKanal();
  // Programm von Hand: /set?prog=<0..3 Kanal>&tage=1234567 (1 = Mo … 7 = So)&zeiten=06:00-08:30,16:00-22:00 (leer = aus)
  // Originalmodus: max. 4 Zeiträume, ein Tag oder alle 7; erweiterter Modus: max. 10, Tage beliebig
  if (server.hasArg("prog")) {
    String tage = server.arg("tage"), zeiten = server.arg("zeiten");
    prog::Window w[prog::WINDOWS];
    int n = 0, pos = 0;
    uint8_t mask = 0;
    for (char c : tage)
      if (c >= '1' && c <= '7') mask |= 1u << (c - '1');
    bool ok = true;
    while (ok && pos < (int)zeiten.length()) {
      int end = zeiten.indexOf(',', pos);
      if (end < 0) end = zeiten.length();
      unsigned h1, m1, h2, m2;
      if (n >= prog::WINDOWS || sscanf(zeiten.substring(pos, end).c_str(), "%u:%u-%u:%u", &h1, &m1, &h2, &m2) != 4 ||
          h1 > 24 || h2 > 24 || m1 > 59 || m2 > 59)
        ok = false;
      else
        w[n++] = {(uint16_t)(h1 * 60 + m1), (uint16_t)(h2 * 60 + m2)};
      pos = end + 1;
    }
    String why;
    if (!numArg("prog", 10, 0, prog::CHANNELS - 1, &v)) err = "prog: 0 bis 3";
    else if (!ok) err = "Programm: zeiten=hh:mm-hh:mm[,…] (max. " + String(prog::WINDOWS) + ")";
    else if (!prog::setDays(v, mask, w, n, &why)) err = why;
  }
  if (server.hasArg("progmodus")) {
    String why;
    String m = server.arg("progmodus");
    if (!prog::setMode(m == "erweitert" ? prog::Mode::Erweitert : prog::Mode::Original, &why)) err = why;
  }
  if (server.hasArg("lernen")) {
    String a = server.arg("lernen");
    if (a == "uebernehmen" && !learn::adopt()) err = "Programme noch nicht fuer alle 7 Tage gelernt";
    if (a == "zuruecksetzen") learn::reset();
  }
  return err;
}

static void handleSet() {
  if (!postOnly()) return;
  String err = applySet();
  if (err.length()) {
    server.send(409, "text/plain; charset=utf-8", err);
    return;
  }
  handleStatus();
}

#ifdef WIFI_SSID
// Eigener Task: Senden an einen langsamen Client blockiert, das darf die Hauptschleife (Watchdog-Kick) nicht aufhalten.
static void webTask(void *) {
  bool started = false;
  for (;;) {
    if (wifiUp && !started) server.begin();
    started = wifiUp;
    if (started) server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(started ? 2 : 100));
  }
}
#endif

#ifdef WIFI_SSID
// Eigener Task: handle() rechnet die Passwortprüfung (10 000 Runden) und blockiert für den ganzen Upload. In der Hauptschleife blieben dabei
// die Watchdog-Kicks aus, schon vor onStart und auch bei falschem Passwort.
static void otaTask(void *) {
  for (;;) {
    if (WiFi.status() == WL_CONNECTED) {
      if (!wifiUp) {
        LOGF("WLAN verbunden %s", WiFi.localIP().toString().c_str());
        ArduinoOTA.begin();
        wifiUp = true;
      }
      ArduinoOTA.handle();   // kehrt nach einem erfolgreichen Update nicht zurück (Neustart)
      control::holdBypass(false);
    } else if (wifiUp) {
      wifiUp = false;
      LOGF("WLAN getrennt");
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
#endif

void init() {
#ifdef WIFI_SSID
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("trimatik-x4");
  WiFi.setSleep(true);   // Modem-Sleep (stromsparend); kein automatischer Light-Sleep
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  ArduinoOTA.setHostname("trimatik-x4");
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([]() {   // OTA nur im Bypass, bis zum Neustart bzw. Abbruch
    control::holdBypass(true);
    control::forceBypass("OTA-Update");
  });
  ArduinoOTA.onEnd([]() { LOGF("OTA fertig"); });
  ArduinoOTA.onError([](ota_error_t e) {
    LOGF("OTA-Fehler %d", (int)e);
  });
  static const char *hdr[] = {"Origin"};
  server.collectHeaders(hdr, 1);
  server.on("/", handleUi);
  server.on("/verlauf", handleHistory);
  server.on("/codierung", handleCodier);
  server.on("/experte", HTTP_POST, handleExpert);
  server.on("/codieren", HTTP_POST, handleCodierWrite);
  server.on("/status.json", handleStatus);
  server.on("/log", handleLog);
  server.on("/panel_trace", handlePanelTrace);
  server.on("/set", handleSet);
  server.on("/meldungen", handleNotices);
  server.on("/lernen", handleLearn);
#ifdef TEST_HAENGER
  server.on("/test_haenger", []() {
    control::testBlock(constrain(server.arg("ms").toInt(), 0, 3000));
    server.send(200, "text/plain", "ok");
  });
#endif
  xTaskCreatePinnedToCore(otaTask, "ota", 8192, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(webTask, "web", 8192, nullptr, 1, nullptr, 0);   // Kern 0 wie WLAN, Bus auf Kern 1
#endif
}
}  // namespace net
