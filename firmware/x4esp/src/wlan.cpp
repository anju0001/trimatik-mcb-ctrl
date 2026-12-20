#include "wlan.h"
#include <DNSServer.h>
#include <Preferences.h>
#include <WiFi.h>
#include "log.h"
#include "speicher.h"
#include "notice.h"
#include "wlan_liste.h"
#if __has_include("secrets.h") && !defined(RELEASE)   // weitergegebene Dateien enthalten keine Zugangsdaten
#include "secrets.h"
#endif

namespace wlan {
static constexpr const char *AP_NAME = "Trimatik-Einrichtung";
static constexpr uint32_t VERSUCH_MS = 40000, VERSUCH_DHCP_MS = 90000, PROBE_MS = 40000, PROBE_DHCP_MS = 75000, WARTE_MS = 600000, AP_NACH_MS = 180000, AP_HAND_MS = 600000, AP_NACHLAUF_MS = 60000,
                          AP_RUHE_MS = 300000, AP_RUHE_MAX_MS = 600000, AP_NEU_MS = 5000;
static const IPAddress AP_IP(192, 168, 4, 1), AP_MASKE(255, 255, 255, 0);

static SemaphoreHandle_t mtx;   // schützt alles bis zur Leerzeile; nur kurz halten, nie während WiFi-Aufrufen
struct Lock {
  Lock() { xSemaphoreTake(mtx, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mtx); }
};
static wlanl::Liste liste = {};
static wlanl::Netz auftrag;                    // Befehl aus dem Web-Task
static bool hatAuftrag = false, willSuche = false, willAp = false;
static uint32_t tAuftrag = 0;
static char probeName[33] = "";                // zuletzt probiertes Netz
static enum : uint8_t { KEINE, LAEUFT, WARTET, OK, FEHLER } probe = KEINE;
static String probeFehler, gefunden = "null";  // gefunden: JSON-Liste
static bool sucht = false, bestaetigt = false;

static Preferences prefs;
static DNSServer dns;
static volatile bool up = false, ap = false;
static volatile uint8_t grund = 0, letzter = 0;   // Trennungsgrund dieses Anlaufs / seit dem Start des Versuchs (für die Meldung)
static volatile uint32_t tApBenutzt = 0, tApErst = 0;
static volatile bool apJeBenutzt = false;
static wlanl::Netz jetzt = {};                 // laufender Verbindungsversuch bzw. verbundenes Netz (nur tick)
static char vorher[33] = "";                   // Netz vor dem Wechsel; leer = war nicht verbunden
static int nr = 0;
static uint32_t tStart = 0, tBegin = 0, tOffline = 0, tVerbunden = 0, tApHand = 0, tWarte = 0, tApVersuch = 0;
static bool apHand = false, apVersucht = false;

bool verbunden() { return up; }
bool apOffen() { return ap; }
void apBenutzt() {
  uint32_t now = millis();
  if (!apJeBenutzt || now - tApBenutzt > AP_RUHE_MS) tApErst = now;
  tApBenutzt = now;
  apJeBenutzt = true;
}
void bestaetige() {
  Lock l;
  if (probe == WARTET) bestaetigt = true;
}

static void begin() {
  tBegin = millis();
  grund = 0;
  WiFi.disconnect(false, false, 1500);   // wartet, bis die alte Verbindung weg ist: sonst gälte sie als Erfolg des neuen Versuchs
  WiFi.begin(jetzt.ssid, jetzt.pw[0] ? jetzt.pw : nullptr);
}
static void starte(const wlanl::Netz &n) {
  jetzt = n;
  tStart = millis();
  letzter = 0;
  begin();
}
static void speichere() { speicher::bytes(prefs, "netze", &liste, sizeof(liste)); }   // unter Lock

static String grundText() {
  switch (letzter) {
    case 0: return "Keine Antwort";
    case WIFI_REASON_NO_AP_FOUND: return "Netz nicht gefunden (Name, Reichweite; nur 2,4 GHz)";
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_HANDSHAKE_TIMEOUT: return "Anmeldung abgelehnt, vermutlich falsches Passwort (Grund " + String(letzter) + ")";
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD: return "Verschluesselung passt nicht (mindestens WPA2)";
    default: return "Verbindung nicht moeglich (Grund " + String(letzter) + ")";
  }
}

static void oeffneAp(uint32_t now) {
  if (apVersucht && now - tApVersuch < AP_NEU_MS) return;
  apVersucht = true;
  tApVersuch = now;
  if (!WiFi.isConnected()) {   // mitten im Verbindungsversuch lehnt der Treiber die Einstellungen ab
    WiFi.disconnect();
    tBegin = now;
    delay(100);
  }
  if (!WiFi.softAPConfig(AP_IP, AP_IP, AP_MASKE) || !WiFi.softAP(AP_NAME)) {
    WiFi.enableAP(false);
    LOGF("WLAN Einrichtung laesst sich nicht oeffnen");
    return;
  }
  ap = true;
  dns.start(53, "*", AP_IP);   // jede Adresse führt zur Einrichtungsseite
  apJeBenutzt = false;
  LOGF("WLAN Einrichtung offen");
}
static void schliesseAp() {
  dns.stop();
  if (!WiFi.enableAP(false)) return;
  ap = false;
  LOGF("WLAN Einrichtung geschlossen");
}

static void ladeSuche() {
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return;
  String j = "[";
  for (int i = 0, k = 0; i < n && k < 20; i++) {   // nach Stärke sortiert; je Name nur das stärkste
    String s = WiFi.SSID(i);
    bool da = !s.length();
    for (int m = 0; m < i && !da; m++) da = WiFi.SSID(m) == s;
    if (da) continue;
    j += String(k++ ? "," : "") + "{\"ssid\":" + wlanl::json(s.c_str()).c_str() + ",\"rssi\":" + String(WiFi.RSSI(i)) + ",\"offen\":" +
         (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false") + "}";
  }
  WiFi.scanDelete();
  Lock l;
  gefunden = n < 0 ? "null" : j + "]";
  sucht = false;
}

void init() {
  mtx = xSemaphoreCreateMutex();
  prefs.begin("wlan", false);
  if (prefs.getBytes("netze", &liste, sizeof(liste)) != sizeof(liste) || !wlanl::gueltig(liste)) {
    liste = {};   // erster Start: Netze aus secrets.h einmalig übernehmen
#ifdef WIFI_SSID2
    if (!*wlanl::pruefe(WIFI_SSID2, WIFI_PASSWORD2)) wlanl::vorn(liste, wlanl::netz(WIFI_SSID2, WIFI_PASSWORD2));
#endif
#ifdef WIFI_SSID
    if (!*wlanl::pruefe(WIFI_SSID, WIFI_PASSWORD)) wlanl::vorn(liste, wlanl::netz(WIFI_SSID, WIFI_PASSWORD));
#endif
    speichere();
  }
  WiFi.persistent(false);   // der Treiber schreibt nichts in den Flash: Schreiben hält beide Kerne an (Antwortfenster)
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("trimatik-x4");
  WiFi.setSleep(true);             // Modem-Sleep (stromsparend); kein automatischer Light-Sleep
  WiFi.setAutoReconnect(false);    // macht tick()
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);   // bei mehreren Zugangspunkten den stärksten nehmen
  WiFi.onEvent([](arduino_event_t *e) {
    uint8_t r = e->event_info.wifi_sta_disconnected.reason;
    if (r == WIFI_REASON_ASSOC_LEAVE) return;   // selbst getrennt
    grund = r;
    letzter = r;
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  tOffline = millis();
  if (liste.n) starte(liste.netz[0]);
}

static bool nochmal(uint32_t now) {   // esp_wifi_connect() versucht es nur einmal
  uint32_t d = now - tBegin;
  if (ap) return d > 30000;            // jeder Versuch sucht alle Kanäle ab und stört dabei das Einrichtungs-WLAN
  return d > 15000 || (grund && d > 3000);
}
static void zurueck(const wlanl::Liste &l, const String &warum) {
  {
    Lock g;
    probe = FEHLER;
    probeFehler = warum;
    bestaetigt = false;
  }
  notice::add(notice::HINWEIS, "WLAN-Wechsel gescheitert, zurueck ins bisherige Netz: %s", warum.c_str());
  up = false;
  nr = wlanl::suche(l, vorher);
  if (nr < 0) nr = 0;
  if (l.n) starte(l.netz[nr]);
  else WiFi.disconnect();
}
static void merke() {   // Netz ist bewährt: speichern, hat ab jetzt Vorrang
  Lock g;
  wlanl::vorn(liste, jetzt);
  speichere();
  nr = 0;
  probe = OK;
  bestaetigt = false;
}

void tick() {
  bool suchtNoch = WiFi.scanComplete() == WIFI_SCAN_RUNNING;
  uint32_t now;
  wlanl::Liste l;
  wlanl::Netz neu;
  bool start = false, scan = false, hand = false, probt, scannt, wartet, best;
  {
    Lock g;
    now = millis();   // unter der Sperre: sonst könnte tAuftrag jünger sein
    if (hatAuftrag && !suchtNoch && now - tAuftrag > 1000) {   // die Antwort an den Browser muss vorher noch hinaus
      neu = auftrag;
      hatAuftrag = false;
      start = true;
    }
    scan = willSuche;
    hand = willAp;
    willSuche = willAp = false;
    l = liste;
    probt = probe == LAEUFT && !hatAuftrag;   // bis zum Start des Auftrags gilt tStart noch für den alten Versuch
    wartet = probe == WARTET;
    best = bestaetigt;
    scannt = sucht;
  }
  if (hand) {
    apHand = true;
    tApHand = now;
  }
  if (start) {
    WiFi.scanDelete();
    {
      Lock g;
      sucht = false;
    }
    strcpy(vorher, up ? jetzt.ssid : "");
    up = false;
    LOGF("WLAN Wechsel wird probiert");
    starte(neu);
    return;
  }
  if (scan && !scannt) {
    if (!up) WiFi.disconnect();   // während eines Verbindungsversuchs lehnt der Treiber die Suche ab
    bool ok = WiFi.scanNetworks(true) != WIFI_SCAN_FAILED;
    Lock g;
    sucht = ok;
    if (!ok) gefunden = "null";
    tStart = tBegin = now;
    return;
  }
  if (scannt) {
    ladeSuche();
    tBegin = now - 15000;   // danach gleich weiter verbinden
    return;
  }

  // Nicht WiFi.status(): bleibt nach manchen Trennungen (Grund 2) auf „verbunden“ stehen
  bool c = WiFi.isConnected(), assoziiert = WiFi.STA.connected();
  if (c && !up && WiFi.SSID() != jetzt.ssid) c = assoziiert = false;   // Trennen schlug fehl: noch das alte Netz
  uint32_t dauer = now - tStart;
  if (wartet && best) {
    merke();
    LOGF("WLAN Wechsel bestaetigt");
    wartet = false;
  }
  if (c) {
    tOffline = now;
    if (!up) {
      up = true;
      tVerbunden = now;
      LOGF("WLAN verbunden %s", WiFi.localIP().toString().c_str());
      if (probt) {   // auch, wenn das Board vorher offline war: verbunden heißt noch nicht erreichbar
        Lock g;
        probe = WARTET;
        bestaetigt = false;
        tWarte = now;
        return;
      }
    }
  } else if (up) {
    up = false;
    LOGF("WLAN getrennt");
    starte(jetzt);
  } else if (probt) {
    if (dauer > (assoziiert ? PROBE_DHCP_MS : PROBE_MS)) {
      zurueck(l, assoziiert ? String("Das Netz vergibt keine Adresse (DHCP)") : grundText());
      return;
    }
    if (!assoziiert && nochmal(now)) begin();
  } else if (wartet) {
    if (!assoziiert && nochmal(now)) begin();
  } else if (l.n) {
    // Bedient gerade jemand die Einrichtungsseite, stören die Kanalwechsel. Begrenzt, und ein bloß verbundenes Handy zählt nicht.
    bool ruhe = ap && apJeBenutzt && (int32_t)(now - tApBenutzt) < (int32_t)AP_RUHE_MS && (int32_t)(now - tApErst) < (int32_t)AP_RUHE_MAX_MS;
    if (!ruhe && dauer > (assoziiert ? VERSUCH_DHCP_MS : VERSUCH_MS)) {
      nr = (nr + 1) % l.n;
      starte(l.netz[nr]);
    } else if (!ruhe && !assoziiert && nochmal(now)) begin();
  }
  if (wartet && now - tWarte > WARTE_MS) {
    zurueck(l, "Im neuen Netz hat 10 Minuten lang niemand die Seite des Boards geoeffnet");
    return;
  }

  if (apHand && now - tApHand > AP_HAND_MS) apHand = false;
  if (!ap && !probt && (apHand || (!c && (!l.n || now - tOffline > AP_NACH_MS)))) oeffneAp(now);
  else if (ap && c && !wartet && !apHand && now - tVerbunden > AP_NACHLAUF_MS) schliesseAp();
}

String verbinde(const String &ssid, const String &pw, bool gespeichert) {
  Lock g;
  if (probe == LAEUFT) return "Es wird gerade ein Netz probiert";
  if (probe == WARTET) return "Das zuletzt gewaehlte Netz ist noch nicht bestaetigt: dort die Seite des Boards oeffnen oder 10 Minuten warten";
  wlanl::Netz x;
  if (gespeichert) {
    int i = wlanl::suche(liste, ssid.c_str());
    if (i < 0) return "Netz ist nicht gespeichert";
    x = liste.netz[i];
  } else {
    const char *f = wlanl::pruefe(ssid.c_str(), pw.c_str());
    if (*f) return f;
    x = wlanl::netz(ssid.c_str(), pw.c_str());
  }
  auftrag = x;
  hatAuftrag = true;
  tAuftrag = millis();
  strcpy(probeName, x.ssid);
  probeFehler = "";
  probe = LAEUFT;
  return "";
}

String loesche(const String &ssid) {
  String da = WiFi.isConnected() ? WiFi.SSID() : String();
  Lock g;
  if (probe == LAEUFT) return "Es wird gerade ein Netz probiert";
  int i = wlanl::suche(liste, ssid.c_str());
  if (i < 0) return "Netz ist nicht gespeichert";
  if (da == ssid) return "Das Board ist mit diesem Netz verbunden: erst in ein anderes wechseln";
  wlanl::loesche(liste, i);
  speichere();
  return "";
}

void suche() {
  Lock g;
  if (probe != LAEUFT) willSuche = true;
}
void apOeffnen() {
  Lock g;
  willAp = true;
}

String json() {
  bool c = WiFi.isConnected();
  String name = c ? WiFi.SSID() : String(), ip = c ? WiFi.localIP().toString() : String();
  int rssi = c ? WiFi.RSSI() : 0;
  Lock g;
  static const char *P[] = {"keine", "laeuft", "wartet", "ok", "fehler"};
  String j = "{\"verbunden\":" + String(c ? wlanl::json(name.c_str()).c_str() : "null") + ",\"ip\":\"" + ip + "\",\"rssi\":" + String(rssi) + ",\"netze\":[";
  for (int i = 0; i < liste.n; i++) j += String(i ? "," : "") + wlanl::json(liste.netz[i].ssid).c_str();
  j += "],\"probe\":{\"stand\":\"" + String(P[probe]) + "\",\"ssid\":" + wlanl::json(probeName).c_str() + ",\"fehler\":" + wlanl::json(probeFehler.c_str()).c_str() + "}";
  j += ",\"sucht\":" + String(sucht || willSuche ? "true" : "false") + ",\"gefunden\":" + gefunden;
  j += ",\"ap\":{\"offen\":" + String(ap || willAp ? "true" : "false") + ",\"name\":\"" + AP_NAME + "\"";
  return j + "}}";
}
}  // namespace wlan
