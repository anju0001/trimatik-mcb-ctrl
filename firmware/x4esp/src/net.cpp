#include "net.h"
#include <ArduinoOTA.h>
#include <WebServer.h>
#include <WiFi.h>
#include "bus.h"
#include "control.h"
#include "hw.h"
#include "log.h"
#include "matrix.h"
#include "learn.h"
#include "notice.h"
#include "prog.h"
#include "texts.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#warning "include/secrets.h fehlt (Vorlage secrets.h.example): ohne WLAN gebaut"
#endif

namespace net {
static WebServer server(80);
static bool wifiUp = false;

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

static void handleStatus() {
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
       ",\"stoerung\":" + String(control::stoerungBlinkt() ? "true" : "false") + "}";
  j += ",\"bus\":{\"cpu_bytes\":" + String(s.cpuBytes) + ",\"uhr_bytes\":" + String(s.uhrBytes) +
       ",\"cpu_fehler\":" + String(s.cpuErr) + ",\"uhr_fehler\":" + String(s.uhrErr) +
       ",\"antworten\":" + String(s.answers) + ",\"unbeantwortet\":" + String(s.unanswered) +
       ",\"echo_flanken\":" + String(hw::echoEdges()) + ",\"abstand_nach_7F_ms\":" + String(s.gap7F) +
       ",\"angenommen\":" + String(s.accepted) + ",\"ignoriert\":" + String(s.ignored) +
       ",\"antwortzeit_us\":{\"anzahl\":" + String(s.latCount) + ",\"min\":" + String(s.latMinUs) + ",\"mittel\":" +
       String(s.latAvgUs) + ",\"max\":" + String(s.latMaxUs) + ",\"ueber_600\":" + String(s.latOver) +
       ",\"ohne_flanke\":" + String(s.latNoEdge) + "},\"pruefimpulse\":" + String(s.probes) +
       ",\"pruefimpuls_auffaellig\":" + String(s.probeSuspect) + "}";
  j += ",\"uptime_s\":" + String(millis() / 1000) + ",\"rssi\":" + String(WiFi.RSSI()) + "}";
  server.send(200, "application/json", j);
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
static void handleLearn() {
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
  server.send(200, "application/json", j + "]}");
}

static void handleNotices() {
  if (server.hasArg("quittieren")) notice::ack(server.arg("quittieren").toInt());   // 0 = alle
  static notice::Entry list[24];
  int n = notice::list(list, 24);
  String j = "[";
  for (int i = 0; i < n; i++) {
    const notice::Entry &e = list[i];
    j += String(i ? "," : "") + "{\"id\":" + String(e.id) + ",\"zeit\":" + jstr(e.when) + ",\"ms\":" + String(e.ms) +
         ",\"art\":" + jstr(e.level == notice::FEHLER ? "Fehler" : "Hinweis") + ",\"quittiert\":" +
         String(e.acked ? "true" : "false") + ",\"text\":" + jstr(e.text) + "}";
  }
  server.send(200, "application/json", j + "]");
}

// Vorläufig für die Tests am Dummy:
//   /set?steuerung=0..3 (aus, voll, kanaele, schalter)  /set?halten=60  /set?bypass=1  /set?entsperren=1
//   /set?s4=3  /set?pumpen=02  /set?kanal_maske=44&kanal=00  /set?frei=kanal
//   /set?prog=2&tage=1234567&zeiten=05:30-07:00,17:00-21:00   /set?progmodus=original|erweitert
//   /set?lernen=uebernehmen|zuruecksetzen
static void handleSet() {
  String err;
  if (server.hasArg("steuerung")) {
    int l = server.arg("steuerung").toInt();
    if (l >= 0 && l <= 3) control::setLevel((control::Level)l);
  }
  if (server.hasArg("halten")) control::setRelayHold(server.arg("halten").toInt());
  if (server.hasArg("entsperren")) control::unlock();
  if (server.hasArg("bypass")) control::forceBypass("Web");
  for (int i = 0; i < 6; i++) {
    String k = "s" + String(i + 1);
    if (server.hasArg(k) && !control::setSwitch(i, server.arg(k).toInt())) err = "Schalter werden nicht vom ESP gesteuert";
  }
  if (server.hasArg("pumpen") && !control::setPumps(strtol(server.arg("pumpen").c_str(), nullptr, 16)))
    err = "Schalter werden nicht vom ESP gesteuert";
  if (server.hasArg("kanal_maske") &&
      !control::setKanal(strtol(server.arg("kanal_maske").c_str(), nullptr, 16), strtol(server.arg("kanal").c_str(), nullptr, 16)))
    err = "Kanaele werden nicht vom ESP gesteuert";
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
          m1 > 59 || m2 > 59)
        ok = false;
      else
        w[n++] = {(uint16_t)(h1 * 60 + m1), (uint16_t)(h2 * 60 + m2)};
      pos = end + 1;
    }
    String why;
    if (!ok) err = "Programm: zeiten=hh:mm-hh:mm[,…] (max. " + String(prog::WINDOWS) + ")";
    else if (!prog::setDays(server.arg("prog").toInt(), mask, w, n, &why)) err = why;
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
  if (err.length()) {
    server.send(409, "text/plain; charset=utf-8", err);
    return;
  }
  handleStatus();
}

void init() {
#ifdef WIFI_SSID
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("trimatik-x4");
  WiFi.setSleep(true);   // Modem-Sleep (stromsparend); kein automatischer Light-Sleep
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  ArduinoOTA.setHostname("trimatik-x4");
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([]() { control::forceBypass("OTA-Update"); });   // OTA nur im Bypass
  ArduinoOTA.onEnd([]() { LOGF("OTA fertig"); });
  ArduinoOTA.onError([](ota_error_t e) { LOGF("OTA-Fehler %d", (int)e); });
  server.on("/", handleStatus);
  server.on("/status.json", handleStatus);
  server.on("/log", handleLog);
  server.on("/set", handleSet);
  server.on("/meldungen", handleNotices);
  server.on("/lernen", handleLearn);
#endif
}

void loop() {
#ifdef WIFI_SSID
  if (WiFi.status() == WL_CONNECTED) {
    if (!wifiUp) {
      wifiUp = true;
      LOGF("WLAN verbunden %s", WiFi.localIP().toString().c_str());
      ArduinoOTA.begin();
      server.begin();
    }
    ArduinoOTA.handle();
    server.handleClient();
  } else if (wifiUp) {
    wifiUp = false;
    LOGF("WLAN getrennt");
  }
#endif
}
}  // namespace net
