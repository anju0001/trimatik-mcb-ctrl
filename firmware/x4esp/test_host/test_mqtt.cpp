// src/mqtt.cpp am PC: echte Sockets, die Uhr läuft zehnmal so schnell. Befehle kommen zeilenweise von test_mqtt.py (siehe run_mqtt.sh).
#include <poll.h>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <sstream>
#include <thread>
#include <vector>
using std::min;
#define main api_main   // Nachbildungen von Regelung und Bus aus dem API-Test
#include "test_api.cpp"
#undef main
#include <Preferences.h>
#include <WiFi.h>
typedef void *TaskHandle_t;
static struct { uint64_t getEfuseMac() { return 0xC3B2A1000000ull; } } ESP;
static int uxTaskGetStackHighWaterMark(TaskHandle_t) { return 0; }
static void vTaskDelay(int) {}
#define pdMS_TO_TICKS(x) (x)
#define pdPASS 1
static int xTaskCreatePinnedToCore(void (*)(void *), const char *, int, void *, int, TaskHandle_t *, int kern) { if (kern != 0) exit(1); return pdPASS; }
#include "../src/mqtt.cpp"
#include "speicher_sofort.h"
FakeWiFi WiFi;
std::map<std::string, std::string> nvs;
static bool netz = true, schreibt = false;
bool wlan::verbunden() { return netz; }
bool update::laeuft() { return schreibt; }
void logbuf::printf(const char *, ...) {}

int main() {
  std::thread([] { auto t0 = std::chrono::steady_clock::now();
    for (;;) { __atomic_store_n(&T, 4294960000u + (uint32_t)(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count() * 10), __ATOMIC_RELAXED); usleep(500); } }).detach();   // über den Überlauf von millis() hinweg
  usleep(5000);
  el = {{0x25, 0xC5}, {0x31, 0x81}, {0x32, 0xFF}, {0x33, 0x4D}, {0x35, 0x45}, {0x2F, 0}};
  panelAlt = 900;
  mqtt::init();
  std::string z;
  for (;;) {
    pollfd p = {0, POLLIN, 0};
    if (poll(&p, 1, 10) > 0) {
      if (!std::getline(std::cin, z)) _exit(0);
      std::vector<std::string> a;
      std::stringstream s(z);
      for (std::string t; std::getline(s, t, '\t');) a.push_back(t);
      if (a[0] == "speichere") std::cout << mqtt::speichere(a[1] == "1", a[2], atol(a[3].c_str()), a[4], a.size() > 5 ? a[5] : "", a.size() > 5) << std::endl;
      else if (a[0] == "json") std::cout << mqtt::json() << std::endl;
      else {
        if (a[0] == "level") lv = (control::Level)atoi(a[1].c_str()), md = atoi(a[1].c_str()) ? control::Mode::Active : control::Mode::Bypass;
        if (a[0] == "wlan") netz = a[1] == "1";
        if (a[0] == "update") schreibt = a[1] == "1";
        if (a[0] == "el") el[strtol(a[1].c_str(), nullptr, 16)] = strtol(a[2].c_str(), nullptr, 16);
        std::cout << std::endl;
      }
    }
    mqtt::tick();
    if (sperre) { puts("FEHLER: Sperre nicht freigegeben"); _exit(1); }
  }
}
