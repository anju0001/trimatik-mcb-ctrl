#include "net.h"
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include "lwip/sockets.h"
#include "esp_app_desc.h"
#include "api.h"
#include "bus.h"
#include "config.h"
#include "codier.h"
#include "control.h"
#include "hist.h"
#include "hw.h"
#include "log.h"
#include "speicher.h"
#include "matrix.h"
#include "mqtt.h"
#include "learn.h"
#include "notice.h"
#include "prog.h"
#include "rtc.h"
#include "temp.h"
#include "texts.h"
#include "freigabe.h"
#include "web_update.h"
#include "wlan.h"
#include "wlan_liste.h"
#include "version.h"   // ebenso
#include "web_ui.h"   // erzeugt von web/build_web.py
#if defined(RELEASE)
// ohne Zugangsdaten: kein ArduinoOTA, WLAN nur über die Einrichtung
#elif __has_include("secrets.h")
#include "secrets.h"
#else
#warning "include/secrets.h fehlt (Vorlage secrets.h.example): ohne OTA gebaut, WLAN nur ueber die Einrichtung"
#endif

namespace net {
static WebServer server(80);
static TaskHandle_t hOta = nullptr, hWeb = nullptr;

// Befehle nur per POST und nur von der eigenen Seite: Sonst könnte jede fremde Webseite im Browser eines Bewohners die Heizung verstellen.
// Host prüfen hält auch fremde Namen ab, die auf die Adresse des Boards zeigen (DNS-Rebinding). curl ohne Origin geht weiter.
static bool eigeneSeite() {
  String host = server.hostHeader(), origin = server.header("Origin");
  String name = host.substring(0, host.indexOf(':') < 0 ? host.length() : host.indexOf(':'));
  name.toLowerCase();
  IPAddress ip;
  return (ip.fromString(name) || name == "trimatik-x4" || name.startsWith("trimatik-x4.")) && (!origin.length() || origin == "http://" + host);
}
static bool ownSite() {
  bool ok = eigeneSeite();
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
  uint32_t hFrei = ESP.getFreeHeap(), hMin = ESP.getMinFreeHeap(), hBlock = ESP.getMaxAllocHeap();   // läuft den ganzen Speicher ab: vor der Sperre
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
       ",\"kanal_quelle\":" + jstr(e.kanalFromProg ? "ESP-Programm" : "Schaltuhr") + ",\"hand_kanal\":\"" + hex2(e.ovKanalMask) + "\",\"hand_wert\":\"" + hex2(e.ovKanalWert) + "\"}";
  j += ",\"warmwasser_jetzt\":{\"aktiv\":" + String(e.wwJetzt ? "true" : "false") + ",\"code\":" + String(e.wwCode) + "}";
  j += ",\"esp_soll\":{\"s\":[";
  for (int i = 0; i < 6; i++) j += String(i ? "," : "") + e.espS[i];
  j += "],\"zeit\":[";
  for (int i = 0; i < 6; i++) j += String(i ? "," : "") + (e.zeitS[i] == prog::KEIN_WERT ? String("null") : String(e.zeitS[i]));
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
    j += ",\"system\":{\"version\":\"" FW_VERSION "\",\"build\":\"" + String(sha) + "\",\"reset_grund\":" + String(h.resetReason) + ",\"fehler_resets\":" + String(h.badResets) +
         ",\"haenger\":" + String(h.stalls) + ",\"kick_abstand_max_ms\":" + String(h.kickGapMaxMs) + ",\"sperre_max_us\":" + String(h.guardMaxUs) + ",\"heap_frei\":" +
         String(hFrei) + ",\"heap_min\":" + String(hMin) + ",\"heap_block\":" + String(hBlock) +
         ",\"stapel_frei\":[" + String(hOta ? uxTaskGetStackHighWaterMark(hOta) : 0) + "," + String(hWeb ? uxTaskGetStackHighWaterMark(hWeb) : 0) + "],\"update\":\"" + (freigabe::offen() ? "auf Probe" : "freigegeben") + "\"}";
  }
  j += ",\"rtc\":" + jstr(rtc::state() == rtc::State::Ok ? "ok" : rtc::state() == rtc::State::Invalid ? "ungueltig" : "keine");
  {
    rtc::Info r = rtc::info();
    static const char *B[] = {"ungeprueft", "gehalten", "leer"};
    char t[200];
    snprintf(t, sizeof(t), ",\"rtc_info\":{\"zeit\":%lld,\"abweichung_ms\":%ld,\"gemessen\":%lld,\"batterie\":\"%s\",\"batterie_zeit\":%lld}", (long long)r.zeit,
             (long)r.abweichungMs, (long long)(r.gemessen ? r.gemessenT : 0), B[(int)r.batterie], (long long)r.batterieT);
    j += t;
  }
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

// Archiv für den Export: n Sektoren (höchstens 16 = 64 kB) ab dem ab-ten, ältester = 0. Die Seite macht daraus CSV.
static void handleArchiv() {
  uint32_t ab = strtoul(server.arg("ab").c_str(), nullptr, 10), n = strtoul(server.arg("n").c_str(), nullptr, 10), alle = hist::sektoren();
  if (ab >= alle || n < 1 || n > 16) {
    server.send(404, "text/plain; charset=utf-8", "Diesen Abschnitt gibt es nicht");
    return;
  }
  n = min(n, alle - ab);
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(n * 4096);
  server.send(200, "application/octet-stream", "");
  for (uint32_t i = 0; i < n; i++) {
    const uint8_t *p = hist::sektor(ab + i);
    if (!p) break;
    server.sendContent((const char *)p, 4096);
  }
}

// /codierung zeigt, sichern=1 sichert den aktuellen Stand im ESP, loeschen=1 vergisst Stand und Sicherung (beides nur per POST,
// kein Schreiben zur Regelung)
static void handleCodier() {
  if ((server.hasArg("sichern") || server.hasArg("loeschen")) && !postOnly()) return;
  String j;
  bool ok = true, busy = false;
  {
    control::Guard g;
    if (server.hasArg("loeschen")) {
      busy = codier::busy();
      ok = !busy;
      if (ok) codier::vergessen();
    } else if (server.hasArg("sichern")) ok = codier::backup();
    j = codier::json();
  }
  if (!ok) server.send(409, "text/plain; charset=utf-8", busy ? "Es laeuft gerade ein Schreibvorgang" : "Codierung noch nicht vollständig empfangen");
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
  String j = "{\"progmodus\":" + jstr(prog::mode() == prog::Mode::Original ? "Original" : "Erweitert") + ",\"folgt\":" + String(learn::follows() ? "true" : "false") + ",\"vollstaendig\":" + String(learn::complete() ? "true" : "false") + ",\"tage\":[";
  for (int d = 0; d < 7; d++) {
    learn::DayStatus s = learn::day(d);
    j += String(d ? "," : "") + "{\"bekannt\":" + String(s.known ? "true" : "false") + ",\"unklar\":" +
         String(s.unclear ? "true" : "false") + ",\"abweichend\":" + String(s.differs ? "true" : "false") +
         ",\"bestaetigt\":" + String(s.confirmed) + ",\"gesehen\":" + String(s.percent) + "}";
  }
  j += "],\"gelernt\":[";
  for (int c = 0; c < prog::CHANNELS; c++) j += String(c ? "," : "") + progJson(learn::learned(c));
  j += "],\"beobachtet\":[";   // auch Unvollständiges, "?" = Schaltpunkt noch nicht gesehen
  for (int c = 0; c < prog::CHANNELS; c++) {
    j += c ? ",[" : "[";
    for (int d = 0; d < 7; d++) {
      lern::Fenster f[prog::WINDOWS];
      int n = min(learn::windows(c, d, f, prog::WINDOWS), prog::WINDOWS);
      j += d ? ",[" : "[";
      for (int i = 0; i < n; i++) {
        auto zeit = [](int m) {
          char b[8] = "?";
          if (m >= 0) snprintf(b, sizeof(b), "%02d:%02d", m / 60, m % 60);
          return String(b);
        };
        j += String(i ? ",\"" : "\"") + zeit(f[i].an) + "-" + zeit(f[i].ab) + "\"";
      }
      j += "]";
    }
    j += "]";
  }
  j += "],\"esp\":[";
  for (int c = 0; c < prog::CHANNELS; c++) j += String(c ? "," : "") + progJson(prog::get(c));
  return j + "],\"sonder\":" + prog::sonderJson() + "}";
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
  if (server.hasArg("warmwasser")) {
    String a = server.arg("warmwasser"), why;
    if (a == "aus") control::wwStop("abgebrochen");
    else if (a != "jetzt") err = "warmwasser: jetzt oder aus";
    else if (!control::wwStart(&why)) err = why;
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
    else learn::ownPrograms();
  }
  // Abweichende Einstellwerte, immer die ganze Liste: /set?sonder=<an>,<Schalter 1..3>,<Code>,<Tage>,<hh:mm-hh:mm>;…  (leer = keine)
  if (server.hasArg("sonder")) {
    String why;
    if (!prog::setSonder(server.arg("sonder"), &why)) err = why;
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

// GET zeigt; POST aktion=suchen | verbinden (ssid, passwort) | wechseln (ssid, gespeichert) | loeschen (ssid) | ap (Einrichtungs-WLAN 10 min öffnen)
static bool heimnetz = false;   // laufende Anfrage, entschieden in nurEinrichtung()
static bool adresse(int (*f)(int, sockaddr *, socklen_t *), int fd, uint32_t *ip) {
  sockaddr_storage s;
  socklen_t n = sizeof(s);
  if (fd < 0 || f(fd, (sockaddr *)&s, &n) != 0) return false;
  if (s.ss_family == AF_INET) *ip = ntohl(((sockaddr_in *)&s)->sin_addr.s_addr);
  else if (s.ss_family == AF_INET6 && IN6_IS_ADDR_V4MAPPED(&((sockaddr_in6 *)&s)->sin6_addr)) {
    const uint8_t *b = ((sockaddr_in6 *)&s)->sin6_addr.s6_addr + 12;
    *ip = (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
  } else return false;
  return true;
}
// Nicht client().remoteIP(): die liefert nach einem Verbindungsabbruch Zufallswerte. Im Zweifel gilt die Anfrage als fremd.
static bool ausHeimnetz() {
  int fd = server.client().fd();
  uint32_t lokal = 0, gegen = 0;
  IPAddress s = WiFi.isConnected() ? WiFi.localIP() : IPAddress(0, 0, 0, 0);
  return adresse(lwip_getsockname, fd, &lokal) && adresse(lwip_getpeername, fd, &gegen) &&
         wlanl::ausHeimnetz(lokal, gegen, (uint32_t)s[0] << 24 | s[1] << 16 | s[2] << 8 | s[3]);
}
static void handleWlan() {
  if (!ownSite()) return;
  if (server.hasArg("aktion")) {
    if (!postOnly()) return;
    String a = server.arg("aktion"), err;
    if (a == "suchen") wlan::suche();
    else if (a == "verbinden") err = wlan::verbinde(server.arg("ssid"), server.arg("passwort"), false);
    else if (a == "wechseln" && heimnetz) err = wlan::verbinde(server.arg("ssid"), "", true);
    else if (a == "loeschen" && heimnetz) err = wlan::loesche(server.arg("ssid"));
    else if (a == "ap" && heimnetz) wlan::apOeffnen();
    else err = "Unbekannter Befehl";
    if (err.length()) {
      server.send(409, "text/plain; charset=utf-8", err);
      return;
    }
  }
  sendJson(wlan::json());
}

// GET zeigt (ohne Passwort); POST an=0|1, host, port, name, passwort (weggelassen = gespeichertes behalten)
static void handleMqtt() {
  if (!ownSite()) return;
  if (server.method() == HTTP_POST) {
    long port = 0;
    String err = !numArg("port", 10, 1, 65535, &port) ? String("Port: 1 bis 65535")
                                                      : mqtt::speichere(server.arg("an") == "1", server.arg("host"), port, server.arg("name"), server.arg("passwort"), server.hasArg("passwort"));
    if (err.length()) {
      server.send(409, "text/plain; charset=utf-8", err);
      return;
    }
  }
  sendJson(mqtt::json());
}

// GET zeigt; POST aktion=installieren | verwerfen (mit token des Expertenmodus)
static void handleUpdate() {
  if (server.hasArg("aktion")) {
    if (!postOnly()) return;
    bool frei;
    {
      control::Guard g;
      frei = codier::freigabe(server.arg("token"));
    }
    String err = !frei ? String("Expertenmodus abgelaufen, bitte neu anmelden") : String();
    if (frei && server.arg("aktion") == "installieren") err = update::installiere();
    else if (frei) update::verwerfe();
    if (err.length()) {
      server.send(409, "text/plain; charset=utf-8", err);
      return;
    }
  }
  sendJson(update::json());
}
// Stück der Datei (höchstens 64 kB): Rohdaten, X-Offset, X-Token. Der Webserver liest den Inhalt VOR nurEinrichtung(), darum hier selbst prüfen.
static bool teilOk = false;
static uint32_t teilAb = 0, teilLen = 0;
static void empfangeTeil() {
  HTTPRaw &r = server.raw();
  if (r.status == RAW_START) {
    teilOk = false;
    teilLen = 0;
    int n = server.clientContentLength();
    if (!ausHeimnetz() || !eigeneSeite() || n <= 0 || n > 65536) return;
    teilAb = strtoul(server.header("X-Offset").c_str(), nullptr, 10);
    control::Guard g;
    teilOk = codier::freigabe(server.header("X-Token"));
  } else if (r.status == RAW_WRITE) {
    if (teilOk) teilOk = update::lege(teilAb, teilLen, r.buf, r.currentSize);
    teilLen += r.currentSize;
  } else if (r.status == RAW_ABORTED) teilOk = false;
}
static void handleTeil() {
  bool ok = teilOk;
  teilOk = false;
  if (!ownSite()) return;
  {
    control::Guard g;
    if (!codier::freigabe(server.header("X-Token"))) ok = false, teilLen = 0;
  }
  String err = ok ? update::uebernimm(teilAb, teilLen) : !teilLen ? String("Expertenmodus abgelaufen, bitte neu anmelden") : String();
  if (err.length()) server.send(409, "text/plain; charset=utf-8", err);
  else sendJson(update::json());   // nicht übernommen (Stelle passt nicht): Die Seite sieht es an "empfangen"
}

// Über das Einrichtungs-WLAN gibt es nur die WLAN-Seite, nie die Bedienung der Heizung
static bool nurEinrichtung(WebServer &, Middleware::Callback next) {
  heimnetz = ausHeimnetz();
  if (heimnetz) {
    bool r = next();
    if (!server.uri().startsWith("/api/")) freigabe::anfrage();    // nicht durch selbsttätige Abfragen anderer Programme; über das WLAN erreichbar: neue Firmware und neues Netz sind bewährt
    wlan::bestaetige();
    return r;
  }
  if (server.method() == HTTP_POST) wlan::apBenutzt();   // nicht bei den selbsttätigen Abfragen des Handys
  if (server.uri() == "/wlan") return next();
  if (server.uri() == "/" && server.hostHeader() == "192.168.4.1") {
    server.sendHeader("Content-Encoding", "gzip");
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8", (const char *)WEB_SETUP_GZ, WEB_SETUP_GZ_LEN);
  } else {   // auch die Prüfadressen der Handys: öffnet dort die Anmeldeseite
    server.sendHeader("Location", "http://192.168.4.1/");
    server.send(302, "text/plain", "");
  }
  return true;
}

// Eigener Task: Senden an einen langsamen Client blockiert, das darf die Hauptschleife (Watchdog-Kick) nicht aufhalten.
static void webTask(void *) {
  bool started = false;
  for (;;) {
    bool up = wlan::verbunden() || wlan::apOffen();
    if (up && !started) server.begin();
    started = up;
    if (started) server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(started ? 2 : 100));
  }
}

// Eigener Task: handle() rechnet die Passwortprüfung (10 000 Runden) und blockiert für den ganzen Upload. In der Hauptschleife blieben dabei
// die Watchdog-Kicks aus, schon vor onStart und auch bei falschem Passwort. Auch das WLAN läuft hier, seine Aufrufe warten teils sekundenlang.
static void otaTask(void *) {
  bool name = false;
#ifdef OTA_PASSWORD
  bool bereit = false;
#endif
  for (;;) {
    speicher::tick();
    wlan::tick();
    update::tick();
    if (!name && wlan::verbunden()) name = MDNS.begin("trimatik-x4");   // unabhängig von ArduinoOTA: auch in der Probezeit erreichbar
#ifdef OTA_PASSWORD
    if (update::laeuft()) bereit = false;   // schreibt selbst und hält den Bypass
    else if ((wlan::verbunden() || wlan::apOffen()) && !freigabe::offen()) {   // auch über das Einrichtungs-WLAN (Passwort)
      if (!bereit) ArduinoOTA.begin();
      bereit = true;
      ArduinoOTA.handle();   // kehrt nach einem erfolgreichen Update nicht zurück (Neustart)
      control::holdBypass(control::OTA, false);
    } else bereit = false;
#endif
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

void init() {
  update::init();
  wlan::init();
#ifdef OTA_PASSWORD
  ArduinoOTA.setHostname("trimatik-x4");
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([]() {   // OTA nur im Bypass, bis zum Neustart bzw. Abbruch
    control::holdBypass(control::OTA, true);
    control::forceBypass("OTA-Update");
  });
  ArduinoOTA.onEnd([]() {
    speicher::leeren();
    LOGF("OTA fertig");
  });
  ArduinoOTA.onError([](ota_error_t e) {
    LOGF("OTA-Fehler %d", (int)e);
  });
#endif
  server.addMiddleware(nurEinrichtung);
  static const char *hdr[] = {"Origin", "X-Token", "X-Offset"};
  server.collectHeaders(hdr, 3);
  server.on("/", handleUi);
  server.on("/verlauf", handleHistory);
  server.on("/verlauf_roh", handleArchiv);
  server.on("/codierung", handleCodier);
  server.on("/experte", HTTP_POST, handleExpert);
  server.on("/codieren", HTTP_POST, handleCodierWrite);
  server.on("/status.json", handleStatus);
  server.on("/log", handleLog);
  server.on("/api/v1/status", HTTP_GET, []() { sendJson(api::status()); });   // Lese-API, siehe api.h
  server.on("/api/v1/verlauf", HTTP_GET, handleHistory);
  server.on("/panel_trace", handlePanelTrace);
  server.on("/set", handleSet);
  server.on("/meldungen", handleNotices);
  server.on("/lernen", handleLearn);
  server.on("/wlan", handleWlan);
  server.on("/mqtt", handleMqtt);
  server.on("/update", handleUpdate);
  server.on("/update_teil", HTTP_POST, handleTeil, empfangeTeil);
#ifdef TEST_HAENGER
  server.on("/test_haenger", []() {
    control::testBlock(constrain(server.arg("ms").toInt(), 0, 3000));
    server.send(200, "text/plain", "ok");
  });
#endif
  xTaskCreatePinnedToCore(otaTask, "ota", 8192, nullptr, 1, &hOta, 0);
  xTaskCreatePinnedToCore(webTask, "web", 12288, nullptr, 1, &hWeb, 0);   // Kern 0 wie WLAN, Bus auf Kern 1
}
}  // namespace net
