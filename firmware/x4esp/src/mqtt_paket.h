// MQTT 3.1.1, nur was ein Sender ohne Abonnement braucht. Ohne Arduino, am PC testbar (test_host/run_mqtt.sh).
#pragma once
#include <stdint.h>
#include <string.h>

namespace mqttp {
// Restlänge (1 bis 4 Byte); Rückgabe = Anzahl Bytes
inline size_t laenge(uint8_t *p, uint32_t n) {
  size_t i = 0;
  do {
    uint8_t b = n & 127;
    n >>= 7;
    p[i++] = b | (n ? 128 : 0);
  } while (n);
  return i;
}
inline size_t text(uint8_t *p, const char *s) {
  size_t n = strlen(s);
  p[0] = n >> 8;
  p[1] = n;
  memcpy(p + 2, s, n);
  return n + 2;
}
// Anmeldung mit hinterlegter Abmeldung (Last Will, behalten). 0 = passt nicht in den Puffer
inline size_t connect(uint8_t *p, size_t platz, const char *id, const char *willThema, const char *will, const char *name, const char *pw, uint16_t keepalive) {
  bool n = name[0], k = n && pw[0];   // Passwort ohne Namen erlaubt MQTT 3.1.1 nicht
  uint32_t rest = 10 + 2 + strlen(id) + 2 + strlen(willThema) + 2 + strlen(will) + (n ? 2 + strlen(name) : 0) + (k ? 2 + strlen(pw) : 0);
  if (rest + 5 > platz) return 0;
  size_t i = 0;
  p[i++] = 0x10;
  i += laenge(p + i, rest);
  i += text(p + i, "MQTT");
  p[i++] = 4;
  p[i++] = 0x02 | 0x04 | 0x20 | (n ? 0x80 : 0) | (k ? 0x40 : 0);   // neue Sitzung, Will mit QoS 0, behalten
  p[i++] = keepalive >> 8;
  p[i++] = keepalive & 255;
  i += text(p + i, id);
  i += text(p + i, willThema);
  i += text(p + i, will);
  if (n) i += text(p + i, name);
  if (k) i += text(p + i, pw);
  return i;
}
// Kopf einer Nachricht (QoS 0); der Inhalt folgt direkt danach
inline size_t publishKopf(uint8_t *p, size_t platz, const char *thema, uint32_t inhalt, bool behalten) {
  size_t t = strlen(thema);
  if (t + 7 > platz) return 0;
  size_t i = 0;
  p[i++] = 0x30 | (behalten ? 1 : 0);
  i += laenge(p + i, 2 + t + inhalt);
  return i + text(p + i, thema);
}
// Verschlüsselt wird nicht, darum nur private Adressen (und das eigene Gerät)
inline bool privat(uint32_t ip) {
  return ip >> 24 == 10 || ip >> 20 == 0xAC1 || ip >> 16 == 0xC0A8 || ip >> 16 == 0xA9FE || ip >> 24 == 127;
}
}  // namespace mqttp
