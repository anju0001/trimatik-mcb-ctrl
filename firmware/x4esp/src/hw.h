// Hardware-nahe Funktionen: Eingänge, 595-Kette + Watchdog-Kick, Relais-PWM, Echo an IO48, LED-Leitungen.
#pragma once
#include <Arduino.h>

namespace hw {
void init();

// 595-Kette: b[0] = U2 (S1 | S4<<4), b[1] = U3 (S2 | S5<<4), b[2] = U4 (S3 | S6<<4), b[3] = U5 (Pumpen Bit 1/2).
// Schreibt 4 Byte, latcht (RCLK = Watchdog-Kick) und liest die Kette über QH' zurück. true = Rücklesen stimmt.
// NUR aufrufen, wenn der ESP übernehmen soll: ohne Kick fallen Relais und /OE nach ≈ 0,47 s ab (gewollt im Bypass).
bool latch595(const uint8_t b[4]);
// SPI-Mutex für den späteren Display-Treiber (jede Display-Übertragung schiebt Müll in die Kette)
void spiLock();
void spiUnlock();

// Relais: an = 100 % für RELAY_PULLIN_MS, danach Halten mit holdPercent; aus = sofort 0 %
void relayOn();
void relayOff();
void relayTick();              // aus der Hauptschleife
bool relayIsOn();
void setRelayHold(uint8_t percent);
// PWM vorübergehend auf 100 % (Prototyp 15.12.2026, M10): jede PWM-Flanke koppelt als Störspitze auf IO48 ein
// (≈ 35 000 Flanken/s). Für Prüfimpuls und Ruhe-Erkennung an IO48 deshalb boosten; danach zurück aufs Halten.
void relayBoost(bool on);
uint8_t relayHold();

// Flanken an IO48 (A zur CPU, CPU-Seite von K5)
uint32_t echoEdges();
int64_t lastEchoUs();       // esp_timer-Zeit der letzten fallenden Flanke
// Erste fallende Flanke nach armEcho() festhalten (Antwortzeit messen): vor dem Senden scharf schalten
void armEcho();
int64_t firstEchoUs();       // 0 = noch keine

// LED-Leitungen X4-19/20 (statisch 5-V-Logik, über Teiler)
bool ledGreen();
bool ledRed();
}  // namespace hw
