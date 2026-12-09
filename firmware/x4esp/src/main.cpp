// X4-Board-Firmware (Grundgerüst). Hardware: hardware/x4_pcb (v2.3), Schaltplan esp32_x3_schaltplan.md,
// Protokoll BUSPROTOKOLL.md. Grundsatz: im Zweifel Bypass – dann arbeitet die Regelung wie original.
#include <Arduino.h>
#include "bus.h"
#include "control.h"
#include "hw.h"
#include "log.h"
#include "matrix.h"
#include "learn.h"
#include "net.h"
#include "prog.h"
#include "esp_log.h"

void setup() {
  esp_log_level_set("*", ESP_LOG_NONE);   // UART0-TX = IO43 = Touch-SDA: keine IDF-Logs
  logbuf::init();
  hw::init();          // Relais sicher aus, Eingänge ohne Pull, USB-Pad aus, SPI
  control::init();     // Einstellungen, Reset-Grund, Boot-Schleifen-Sperre
  prog::init();        // Zeitprogramme, NTP
  learn::init();       // Lernen der Schaltuhr-Programme
  matrix::init();
  bus::init();         // ab hier wird mitgelesen (Bypass)
  net::init();
  enableLoopWDT();     // hängt die Hauptschleife: Task-WDT-Reset; die Relais fallen schon vorher über U6 ab
  // TODO: Display (GxEPD2, UC8253 3,1") + Touch (FT6336U) – Inhalte/Bedienung noch zu klären
  // TODO: DS18B20 an IO20 (OneWire/DallasTemperature)
}

void loop() {
  control::loop();     // Betriebsart, Watchdog-Kick (595 latchen), Prüfungen
  learn::tick();
  net::loop();
  delay(5);
}
