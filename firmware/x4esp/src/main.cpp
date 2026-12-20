// X4-Board-Firmware (Grundgerüst). Hardware: hardware/x4_pcb (v2.3), Schaltplan esp32_x3_schaltplan.md,
// Protokoll BUSPROTOKOLL.md. Grundsatz: im Zweifel Bypass – dann arbeitet die Regelung wie original.
#include <Arduino.h>
#include "bus.h"
#include "codier.h"
#include "control.h"
#include "freigabe.h"
#include "hist.h"
#include "hw.h"
#include "log.h"
#include "speicher.h"
#include "matrix.h"
#include "mqtt.h"
#include "learn.h"
#include "net.h"
#include "prog.h"
#include "rtc.h"
#include "temp.h"
#include "esp_log.h"
#include "esp_timer.h"

void setup() {
  esp_log_level_set("*", ESP_LOG_NONE);   // UART0-TX = IO43 = Touch-SDA: keine IDF-Logs
  logbuf::init();
  freigabe::init();    // neue Firmware auf Probe: Rückfall-Frist läuft ab hier
  speicher::init();    // vor allem, was Einstellungen speichert
  hw::init();          // Relais sicher aus, Eingänge ohne Pull, USB-Pad aus, SPI
  control::init();     // Einstellungen, Reset-Grund, Boot-Schleifen-Sperre
  prog::init();        // Zeitprogramme, NTP
  rtc::init();         // Batterie-Uhr am J3-Kabel, falls vorhanden
  learn::init();       // Lernen der Schaltuhr-Programme
  matrix::init();
  bus::init();         // ab hier wird mitgelesen (Bypass)
  temp::init();       // DS18B20 (eigener Task auf Kern 0)
  codier::init();      // gespeicherte Codierung
  hist::init();        // Verlauf: Archiv im Flash (eigener Task auf Kern 0)
  net::init();         // WLAN, Web-Task (Kern 0)
  mqtt::init();        // Home Assistant, ab Werk aus (eigener Task auf Kern 0)
  enableLoopWDT();     // hängt die Hauptschleife: Task-WDT-Reset; die Relais fallen schon vorher über U6 ab
  // TODO: Display (GxEPD2, UC8253 3,1") + Touch (FT6336U) – Inhalte/Bedienung noch zu klären
}

void loop() {
  {
    int64_t t0 = esp_timer_get_time();
    control::Guard g;
    control::guardGewartet(esp_timer_get_time() - t0);
    control::loop();   // Betriebsart, Watchdog-Kick (595 latchen), Prüfungen
    learn::tick();
    codier::tick();
    hist::tick();
  }
  delay(5);
}
