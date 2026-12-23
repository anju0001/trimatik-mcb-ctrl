#include "mqtt.h"
#include <Preferences.h>
#include <WiFi.h>
#include <errno.h>
#include <fcntl.h>
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "api.h"
#include "log.h"
#include "speicher.h"
#include "mqtt_ha.h"
#include "mqtt_paket.h"
#include "web_update.h"
#include "version.h"
#include "wlan.h"

namespace mqtt {
static constexpr uint32_t TAKT_MS = 30000, PRUEF_MS = 500, STILL_MS = 75000, WARTE_MIN_MS = 10000, WARTE_MAX_MS = 60000, FRIST_MS = 5000;
static constexpr uint16_t KEEPALIVE_S = 60;

static SemaphoreHandle_t mtx;   // schützt alles bis zur Leerzeile; nur kurz halten, nie während der Netzausgabe
struct Lock {
  Lock() { xSemaphoreTake(mtx, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mtx); }
};
static Wahl wahl = {};
static bool neu = false;         // Einstellungen geändert: neu verbinden
static const char *fehler = "";  // letzter Grund, warum es nicht geht
static uint32_t gesendet = 0;

static Preferences prefs;
static TaskHandle_t hTask = nullptr;
static volatile bool steht = false;
static String id, basis;         // id = letzte 3 Byte der MAC; nach init() unverändert
// nur im Task:
static int fd = -1;
static uint32_t angemeldet = 0;  // Bit je Eintrag in WERTE: schon bei Home Assistant angemeldet
static_assert(mqtth::ANZAHL <= 32, "angemeldet hat 32 Bit");
static uint32_t tStatus = 0, tPing = 0, tPruef = 0, tEmpfang = 0, tWarte = 0, warte = 0, kurz = 0;

static void setzeFehler(const char *f) {
  Lock l;
  if (f[0] && strcmp(f, fehler)) LOGF("MQTT %s", f);   // nicht bei jedem neuen Versuch dasselbe
  fehler = f;
}
static void schliesse() {
  if (fd >= 0) close(fd);
  fd = -1;
  steht = false;
}
static void scheitert(const char *f) {
  schliesse();
  setzeFehler(f);
  warte = warte ? min(warte * 2, WARTE_MAX_MS) : WARTE_MIN_MS;
  tWarte = millis();
}

// Alles mit Frist: Der Socket blockiert nicht, gewartet wird nur in select()
static bool bereit(bool schreiben, uint32_t ms) {
  fd_set s;
  FD_ZERO(&s);
  FD_SET(fd, &s);
  timeval t = {(time_t)(ms / 1000), (suseconds_t)(ms % 1000 * 1000)};
  return select(fd + 1, schreiben ? nullptr : &s, schreiben ? &s : nullptr, nullptr, &t) > 0;
}
static bool sende(const void *d, size_t n) {
  const uint8_t *p = (const uint8_t *)d;
  uint32_t t0 = millis();
  while (n) {
    ssize_t r = send(fd, p, n, MSG_NOSIGNAL);
    if (r > 0) {
      p += r;
      n -= r;
      continue;
    }
    uint32_t um = millis() - t0;
    if ((r < 0 && errno != EAGAIN && errno != EWOULDBLOCK) || um >= FRIST_MS || !bereit(true, FRIST_MS - um)) return false;
  }
  return true;
}
static bool publiziere(const String &thema, const String &inhalt, bool behalten) {
  uint8_t k[160];
  size_t n = mqttp::publishKopf(k, sizeof(k), thema.c_str(), inhalt.length(), behalten);
  return n && sende(k, n) && sende(inhalt.c_str(), inhalt.length());
}

static const char *verbinde(const Wahl &w) {   // "" = angemeldet
  addrinfo frage = {}, *a = nullptr;
  frage.ai_family = AF_INET;
  frage.ai_socktype = SOCK_STREAM;
  char port[8];
  snprintf(port, sizeof(port), "%u", w.port);
  if (getaddrinfo(w.host, port, &frage, &a) != 0 || !a) return "Broker nicht gefunden (Name oder Adresse pruefen)";
  sockaddr_in ziel;
  memcpy(&ziel, a->ai_addr, sizeof(ziel));
  freeaddrinfo(a);
  if (!mqttp::privat(ntohl(ziel.sin_addr.s_addr))) return "Broker liegt nicht im Heimnetz (unverschluesselt nur zu privaten Adressen)";
  fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return "Keine Verbindung frei";
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  int e = 0;
  socklen_t el = sizeof(e);
  if (connect(fd, (sockaddr *)&ziel, sizeof(ziel)) != 0 && (errno != EINPROGRESS || !bereit(true, FRIST_MS))) return "Broker antwortet nicht";
  if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &el) != 0 || e) return "Broker lehnt die Verbindung ab (Port pruefen)";

  uint8_t p[400];
  size_t n = mqttp::connect(p, sizeof(p), ("trimatik_" + id).c_str(), (basis + "/online").c_str(), "offline", w.name, w.pw, KEEPALIVE_S);
  bool raus = n && sende(p, n);
  memset(p, 0, sizeof(p));
  if (!raus) return "Broker bricht die Anmeldung ab";
  size_t da = 0;
  for (uint32_t t0 = millis(); da < 4 && millis() - t0 < FRIST_MS;) {
    if (!bereit(false, 500)) continue;
    ssize_t r = recv(fd, p + da, 4 - da, 0);
    if (r > 0) da += r;
    else if (r == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) break;
  }
  if (da < 4 || p[0] != 0x20 || p[1] != 2) return "Keine gueltige Antwort (ist das ein MQTT-Broker ohne TLS?)";
  if (p[3] == 4 || p[3] == 5) return "Anmeldung abgelehnt (Name oder Passwort)";
  return p[3] ? "Broker lehnt die Anmeldung ab" : "";
}

static bool ganz(const String &s) { return s.length() && s[s.length() - 1] == '}'; }   // sonst fehlte Speicher beim Verketten

static bool sendeStatus(const char *ip) {
  String s = api::status();   // hält die Sperre der Hauptschleife nur zum Abschreiben der Werte
  tStatus = millis();
  if (!ganz(s)) return true;   // diese Runde auslassen
  for (int i = 0; i < mqtth::ANZAHL; i++) {
    const mqtth::Wert &w = mqtth::WERTE[i];
    if (angemeldet >> i & 1 || (w.nurWennDa && mqtth::fehlt(w, s))) continue;
    String c = mqtth::config(w, id, basis, ip, FW_VERSION);
    if (!ganz(c)) continue;
    if (!publiziere(mqtth::thema(w, id), c, true)) return false;
    angemeldet |= 1u << i;
    vTaskDelay(pdMS_TO_TICKS(20));   // kein Schwall: Netz, Cache und Speicherbus teilen sich beide Kerne
  }
  if (!publiziere(basis + "/status", s, false)) return false;
  Lock l;
  gesendet++;
  return true;
}

// Geordnet abmelden. Bleibt das aus (Neustart, Stromausfall), meldet der Broker das Board nach 90 s selbst ab.
static void melde_ab() {
  if (fd >= 0 && steht && publiziere(basis + "/online", "offline", true)) {
    static const uint8_t ende[] = {0xE0, 0};
    sende(ende, 2);
  }
  schliesse();
}

static void tick() {
  Wahl w;
  bool frisch;
  {
    Lock l;
    w = wahl;
    frisch = neu;
    neu = false;
  }
  if (frisch) {
    melde_ab();
    setzeFehler("");
    warte = 0;
  }
  if (!w.an || update::laeuft()) {
    melde_ab();
    warte = 0;
    return;
  }
  if (!wlan::verbunden()) {
    if (fd >= 0) {   // wackelndes WLAN: nicht bei jeder Rückkehr sofort alles neu anmelden
      warte = WARTE_MIN_MS;
      tWarte = millis();
    }
    schliesse();
    return;
  }
  uint32_t now = millis();
  String ip = WiFi.localIP().toString();
  if (fd < 0) {
    if (warte && now - tWarte < warte) return;
    const char *f = verbinde(w);
    memset(w.pw, 0, sizeof(w.pw));
    if (f[0]) return scheitert(f);
    angemeldet = 0;
    kurz = api::kurz();
    tEmpfang = tPruef = tPing = millis();
    if (!publiziere(basis + "/online", "online", true) || !sendeStatus(ip.c_str())) return scheitert("Verbindung beim Senden abgerissen");
    warte = 0;
    steht = true;
    setzeFehler("");
    LOGF("MQTT verbunden");
    return;
  }
  // Außer der Antwort auf den Ping kommt nichts: ohne Abonnement. Gelesen wird nur, um zu merken, ob der Broker noch lebt.
  uint8_t weg[32];
  for (;;) {
    ssize_t r = recv(fd, weg, sizeof(weg), 0);
    if (r > 0) {
      tEmpfang = now;
      if (r == (ssize_t)sizeof(weg)) continue;
    } else if (r == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) return scheitert("Broker hat die Verbindung beendet");
    break;
  }
  if (now - tEmpfang > STILL_MS) return scheitert("Broker antwortet nicht mehr");
  if (now - tPruef < PRUEF_MS) return;
  tPruef = now;
  uint32_t k = api::kurz();
  static const uint8_t ping[] = {0xC0, 0};
  bool ok = true;
  if (now - tPing >= TAKT_MS) {   // eigener Takt: auch bei häufigen Wechseln, sonst gälte der Broker als still
    tPing = now;
    ok = sende(ping, 2);
  }
  if (ok && (k != kurz || now - tStatus >= TAKT_MS)) ok = sendeStatus(ip.c_str());
  kurz = k;
  if (!ok) scheitert("Verbindung beim Senden abgerissen");
}

static void task(void *) {
  for (;;) {
    tick();
    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

// Erst, wenn MQTT eingeschaltet ist: ausgeschaltet kostet es keinen Stapel. Kern 0 wie WLAN, Bus auf Kern 1
static bool starte() { return hTask || xTaskCreatePinnedToCore(task, "mqtt", 6144, nullptr, 1, &hTask, 0) == pdPASS; }

void init() {
  mtx = xSemaphoreCreateMutex();
  uint64_t mac = ESP.getEfuseMac();   // niederwertigstes Byte = erstes der Adresse
  char t[8];
  snprintf(t, sizeof(t), "%02x%02x%02x", (unsigned)(mac >> 24 & 255), (unsigned)(mac >> 32 & 255), (unsigned)(mac >> 40 & 255));
  id = t;
  basis = "trimatik/" + id;
  prefs.begin("mqtt", false);
  if (prefs.getBytes("wahl", &wahl, sizeof(wahl)) != sizeof(wahl)) {
    wahl = {};
    wahl.port = 1883;
  }
  if (wahl.an) starte();
}

static String jstr(const char *s) {
  String o = "\"";
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\';
    o += *s;
  }
  return o + "\"";
}
String json() {
  Lock l;
  String j = String("{\"an\":") + (wahl.an ? "true" : "false") + ",\"host\":" + jstr(wahl.host) + ",\"port\":" + String((uint32_t)wahl.port) + ",\"name\":" + jstr(wahl.name);
  j += String(",\"passwort_gesetzt\":") + (wahl.pw[0] ? "true" : "false") + ",\"stand\":\"";
  j += !wahl.an ? "aus" : steht ? "verbunden" : fehler[0] ? "fehler" : "verbindet";
  j += String("\",\"fehler\":") + jstr(wahl.an ? fehler : "") + ",\"thema\":" + jstr(basis.c_str()) + ",\"gesendet\":" + String(gesendet);
  j += String(",\"stapel_frei\":") + String((uint32_t)(hTask ? uxTaskGetStackHighWaterMark(hTask) : 0)) + "}";
  return j;
}

static bool sauber(const String &s) {   // Steuerzeichen sind weder in Namen noch in MQTT-Texten erlaubt
  for (char c : s)
    if ((uint8_t)c < 0x20 || c == 0x7F) return false;
  return true;
}
String speichere(bool an, const String &host, long port, const String &name, const String &pw, bool neuesPw) {
  if (an && !host.length()) return "Adresse des Brokers fehlt";
  if (host.length() > 64 || name.length() > 64 || pw.length() > 64) return "Hoechstens 64 Zeichen je Feld";
  if (!sauber(host) || !sauber(name) || !sauber(pw)) return "Steuerzeichen sind nicht erlaubt";
  for (char c : host)
    if (!isalnum((unsigned char)c) && c != '.' && c != '-' && c != '_') return "Adresse: nur Name oder IP, ohne mqtt:// und ohne Port";
  if (port < 1 || port > 65535) return "Port: 1 bis 65535";
  if (neuesPw && pw.length() && !name.length()) return "Zum Passwort gehoert ein Anmeldename";
  Lock l;
  Wahl w = {};
  w.an = an;
  w.port = port;
  strcpy(w.host, host.c_str());
  strcpy(w.name, name.c_str());
  if (neuesPw) strcpy(w.pw, pw.c_str());
  else if (wahl.pw[0] && name.length()) {
    // sonst ließe sich das gespeicherte Passwort an einen fremden Rechner im Netz schicken
    if (strcmp(w.host, wahl.host) || w.port != wahl.port) return "Anderer Broker: bitte das Passwort neu eingeben";
    memcpy(w.pw, wahl.pw, sizeof(w.pw));
  }
  if (!memcmp(&w, &wahl, sizeof(w))) return "";
  speicher::bytes(prefs, "wahl", &w, sizeof(w));
  wahl = w;
  neu = true;
  if (an && !starte()) return "Zu wenig Speicher, bitte das Board neu starten";
  return "";
}
}  // namespace mqtt
