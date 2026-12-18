// Pinbelegung und Zeitkonstanten (Schaltplan v5.3, Platine v2.3; esp32_x3_schaltplan.md)
#pragma once
#include <stdint.h>

namespace pin {
// SPI: 74HC595-Kette (ohne CS!) und E-Paper teilen sich SCK/MOSI
constexpr int MOSI = 11, SCK = 12;
constexpr int RCLK = 45;          // 595-Latch + Watchdog-Trigger U6 (100k nach GND, Strapping)
constexpr int SERBACK = 19;       // QH' von U5 über R78 (Rücklesen der Kette, als MISO)
constexpr int RELAY = 38;         // Relais-PWM (Q1), in Reihe mit Watchdog-FET Q4
// Bus: UART1 = CPU-Seite, UART2 = Schaltuhr-Seite, 1200 Bd 8E1
constexpr int CPU_RX = 16;        // B von der CPU (J1-9), Teiler
constexpr int CPU_TX = 17;        // A zur CPU (K5a NO), BC547/MMBT3904 -> invertiert
constexpr int UHR_RX = 47;        // A von der Uhr (J2-10), Teiler
constexpr int UHR_TX = 21;        // B zur Uhr (K5b NO), invertiert
constexpr int A_ECHO = 48;        // A zur CPU zurückgelesen (J1-10, R79/R80); RGB-LED des Klons flackert mit
// Matrix (Teiler 100k/200k, HIGH = aktiv)
constexpr int ROW_Z16 = 4, ROW_Z22 = 5, ROW_Z11 = 6, ROW_Z17 = 7;
constexpr int COL_A[4] = {1, 2, 42, 41};    // Spalte A Bit 0..3 = X4-26..23 (Platinenseite J2)
constexpr int COL_B[4] = {15, 13, 40, 39};  // Spalte B Bit 0..3 = X4-12..15
constexpr int LED_GN = 8, LED_RT = 18;      // X4-19 / X4-20
constexpr int ONEWIRE = 20;                 // 2 × DS18B20 (J4/J5)
// Display/Touch (noch nicht benutzt)
constexpr int EPD_CS = 10, EPD_DC = 9, EPD_BUSY = 14;
constexpr int TP_SDA = 43, TP_SCL = 0, TP_INT = 3;
}  // namespace pin

namespace cfgc {
constexpr uint32_t BOOT_BYPASS_MS = 10000;  // nach dem Start mindestens so lange nur mitlesen
constexpr uint32_t KICK_MS = 50;            // 595 neu latchen = Watchdog-Kick (U6 fällt nach ≈ 0,47 s ab)
constexpr uint32_t RELAY_PULLIN_MS = 50;    // Anzug mit 100 %
constexpr uint32_t RELAY_REPULL_MS = 5000;  // so oft wieder kurz 100 %
constexpr uint32_t STALL_MS = 300;          // Kick-Abstand darüber = Hänger (U6 fällt ab ≈ 440 ms)
constexpr uint32_t RELAY_PWM_HZ = 20000;
constexpr uint8_t RELAY_HOLD_MIN = 55;
constexpr uint8_t RELAY_HOLD_DEFAULT = 70;  // Halten in % (Prototyp 15.12.2026: fällt unter 40 % ab -> Reserve)
constexpr uint32_t ROW_SAMPLE_US = 600;     // Spalten spät im 1,04-ms-Zeilenfenster abtasten
constexpr uint32_t TELEGRAM_GAP_US = 25000; // > 25 ms Pause = neues Telegramm
constexpr uint32_t ANSWER_MATCH_US = 30000; // Uhrantwort gehört zur letzten Abfrage, wenn sie so bald kommt
constexpr uint8_t READBACK_FAIL_MAX = 3;    // so viele Fehler beim Rücklesen der 595-Kette -> Bypass
constexpr uint32_t LOCK_RETRY_MS = 6 * 3600000UL;   // aus der Sperre nach 6 h von selbst ein neuer Versuch
constexpr uint8_t BOOTLOOP_MAX = 3;         // so viele Fehler-Resets hintereinander -> Bypass gesperrt
}  // namespace cfgc
