// Nachbau für test_wlan.cpp: Uhr, String, Sperren
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
extern uint32_t T;
void lauf(uint32_t ms);   // Uhr und Funk weiterdrehen
inline uint32_t millis() { return T; }
inline void delay(uint32_t ms) { lauf(ms); }
struct String : std::string {
  String() {}
  String(const char *s) : std::string(s) {}
  String(const std::string &s) : std::string(s) {}
  String(int v) : std::string(std::to_string(v)) {}
  String(uint32_t v) : std::string(std::to_string(v)) {}
  String operator+(const String &o) const { return String((const std::string &)*this + (const std::string &)o); }
  String operator+(const char *o) const { return String((const std::string &)*this + o); }
};
inline String operator+(const char *a, const String &b) { return String(a) + b; }
struct IPAddress {
  uint8_t b[4];
  IPAddress(int a = 0, int c = 0, int d = 0, int e = 0) : b{(uint8_t)a, (uint8_t)c, (uint8_t)d, (uint8_t)e} {}
  uint8_t operator[](int i) const { return b[i]; }
  bool operator==(const IPAddress &o) const { return !memcmp(b, o.b, 4); }
  String toString() const { char t[20]; snprintf(t, sizeof(t), "%d.%d.%d.%d", b[0], b[1], b[2], b[3]); return t; }
};
typedef int *SemaphoreHandle_t;
#define portMAX_DELAY 0
extern int sperre;
#include <cstdlib>
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return &sperre; }
inline void xSemaphoreTake(SemaphoreHandle_t s, int) { if ((*s)++) { puts("FEHLER: Sperre doppelt genommen"); exit(1); } }
inline void xSemaphoreGive(SemaphoreHandle_t s) { --*s; }
