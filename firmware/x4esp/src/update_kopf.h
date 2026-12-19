// Kopf einer Update-Datei (.x4fw): 256 Byte, danach das Firmware-Abbild. Erzeugt von tools/signiere.py.
//   0 Kennung "X4FW" 0 0 0 1 | 8 Größe (LE) | 12 Version (48, mit 0 aufgefüllt) | 60 SHA-256 des Abbilds | 92 Länge der Signatur | 93 Signatur (DER)
// Signiert (ECDSA P-256, SHA-256) sind die Bytes 0 bis 91.
#pragma once
#include <stdint.h>
#include <string.h>
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"

namespace updk {
constexpr uint32_t LEN = 256, SIGNIERT = 92, MAX_BILD = 0x640000, MIN_BILD = 100000;
struct Kopf {
  uint32_t groesse;
  char version[49];
  uint8_t sha[32];
};
inline bool signaturOk(const uint8_t *key, size_t keyLen, const uint8_t *k) {
  uint8_t h[32];
  if (!k[92] || k[92] > 72 || mbedtls_sha256(k, SIGNIERT, h, 0) != 0) return false;
  mbedtls_pk_context c;
  mbedtls_pk_init(&c);
  bool ok = mbedtls_pk_parse_public_key(&c, key, keyLen) == 0 && mbedtls_pk_verify(&c, MBEDTLS_MD_SHA256, h, 32, k + 93, k[92]) == 0;
  mbedtls_pk_free(&c);
  return ok;
}
// "" = ok, sonst Grund
inline const char *lies(const uint8_t *k, const uint8_t *keyA, const uint8_t *keyB, size_t keyLen, Kopf *o) {
  static const uint8_t M[8] = {'X', '4', 'F', 'W', 0, 0, 0, 1};
  if (memcmp(k, M, 8)) return "Das ist keine Update-Datei fuer dieses Board (.x4fw)";
  if (!signaturOk(keyA, keyLen, k) && !signaturOk(keyB, keyLen, k)) return "Die Signatur stimmt nicht: Datei beschaedigt oder nicht vom Hersteller";
  o->groesse = (uint32_t)k[8] | (uint32_t)k[9] << 8 | (uint32_t)k[10] << 16 | (uint32_t)k[11] << 24;
  memcpy(o->version, k + 12, 48);
  o->version[48] = 0;
  memcpy(o->sha, k + 60, 32);
  if (o->groesse < MIN_BILD || o->groesse > MAX_BILD) return "Die Groesse der Firmware passt nicht";
  for (const char *p = o->version; *p; p++)
    if (*p < ' ' || *p > '~' || *p == '"' || *p == '\\') return "Die Versionsangabe ist ungueltig";
  return "";
}
}  // namespace updk
