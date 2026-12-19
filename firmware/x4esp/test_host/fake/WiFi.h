// Nachbau des Funkteils nach STA.cpp/AP.cpp (Arduino-Core 3.3): ein Versuch je begin(), Ereignisse, veralteter status() bei Grund 2
#pragma once
#include <functional>
#include <map>
#include "Arduino.h"
enum { WIFI_REASON_AUTH_EXPIRE = 2, WIFI_REASON_ASSOC_LEAVE = 8, WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT = 15, WIFI_REASON_NO_AP_FOUND = 201, WIFI_REASON_AUTH_FAIL = 202,
       WIFI_REASON_HANDSHAKE_TIMEOUT = 204, WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY = 210, WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD = 211 };
enum { WL_CONNECTED = 3, WL_DISCONNECTED = 6, WIFI_STA = 1, WIFI_ALL_CHANNEL_SCAN = 1, WIFI_AUTH_OPEN = 0, ARDUINO_EVENT_WIFI_STA_DISCONNECTED = 5 };
enum { WIFI_SCAN_RUNNING = -1, WIFI_SCAN_FAILED = -2 };
struct arduino_event_t { struct { struct { uint8_t reason; } wifi_sta_disconnected; } event_info; };
struct Funk { std::string pw; uint32_t verb = 3000, dhcp = 500; bool da = true; };
struct FakeWiFi {
  std::map<std::string, Funk> netze;
  std::string ssid, pw;
  enum { AUS, SUCHT, ASSOZ, IP } z = AUS;
  uint32_t tZ = 0, tScan = 0;
  int st = WL_DISCONNECTED, scan = WIFI_SCAN_FAILED, begins = 0, apVersuche = 0;
  bool apAn = false, apKaputt = false, trennenKaputt = false;
  std::function<void(arduino_event_t *)> ev;
  struct { FakeWiFi *w; bool connected() { return w->z >= ASSOZ; } } STA{this};
  void trenne(int grund) {
    z = AUS;
    if (grund != WIFI_REASON_AUTH_EXPIRE) st = WL_DISCONNECTED;
    arduino_event_t e;
    e.event_info.wifi_sta_disconnected.reason = grund;
    if (ev) ev(&e);
  }
  void schritt() {
    if (scan == WIFI_SCAN_RUNNING && T - tScan > 2500) scan = (int)netze.size();
    Funk *f = netze.count(ssid) && netze[ssid].da ? &netze[ssid] : nullptr;
    if (z == SUCHT && T - tZ > 2500 && !f) trenne(WIFI_REASON_NO_AP_FOUND);
    else if (z == SUCHT && f && T - tZ > f->verb) { if (f->pw == pw) { z = ASSOZ; tZ = T; } else trenne(WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT); }
    else if (z == ASSOZ && f && T - tZ > f->dhcp) { z = IP; st = WL_CONNECTED; }
    else if (z >= ASSOZ && !f) trenne(200);
  }
  void disconnect(bool = false, bool = false, int = 0) { if (z != AUS && !trennenKaputt) trenne(WIFI_REASON_ASSOC_LEAVE); }
  int begin(const char *s, const char *p) { if (z >= ASSOZ) return 4; ssid = s; pw = p ? p : ""; z = SUCHT; tZ = T; begins++; return 0; }
  int status() { return st; }
  bool isConnected() { return z == IP; }
  String SSID() { return String(ssid); }
  IPAddress localIP() { return IPAddress(10, 0, 0, 7); }
  int RSSI() { return -60; }
  int scanComplete() { return scan; }
  int scanNetworks(bool) { if (z == SUCHT) return scan = WIFI_SCAN_FAILED; scan = WIFI_SCAN_RUNNING; tScan = T; return scan; }
  void scanDelete() { if (scan == WIFI_SCAN_RUNNING) { puts("FEHLER: laufende Suche geloescht"); exit(1); } scan = WIFI_SCAN_FAILED; }
  String SSID(int i) { auto it = netze.begin(); while (i--) ++it; return String(it->first); }
  int RSSI(int) { return -50; }
  int encryptionType(int) { return 3; }
  bool softAPConfig(IPAddress, IPAddress, IPAddress) { apAn = true; return true; }
  bool softAP(const char *) { apVersuche++; if (apKaputt || z == SUCHT) return false; return true; }
  bool enableAP(bool an) { apAn = an; return true; }
  void persistent(bool) {} void mode(int) {} void setHostname(const char *) {} void setSleep(bool) {} void setAutoReconnect(bool) {} void setScanMethod(int) {}
  template <class F> void onEvent(F f, int) { ev = f; }
};
extern FakeWiFi WiFi;
