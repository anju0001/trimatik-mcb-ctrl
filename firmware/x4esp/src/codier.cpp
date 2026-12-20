#include "codier.h"
#include <Preferences.h>
#include <time.h>
#include "esp_random.h"
#include "mbedtls/sha256.h"
#include "bus.h"
#include "control.h"
#include "log.h"
#include "speicher.h"
#include "notice.h"
#include "prog.h"

namespace codier {
struct Store {
  uint8_t cur[4], have;      // 0x64..0x67; have: Bit je Byte
  uint8_t bak[4], hasBak;
  uint32_t curT, bakT;       // Unixzeit, 0 = ohne gültige Uhrzeit
  uint8_t soll[4], pruef;    // zuletzt geschrieben; pruef: 0 nichts, 1 wartet aufs Einschalten, 2 bestätigt, 3 abweichend
};
static Store s = {};
static Preferences prefs;
static bool dirty = false;
static uint32_t tChange = 0;
static uint8_t salt[16], hash[32];   // Passwort des Expertenmodus
static bool hasPw = false;
static void writeTick();
static void verifyTick();
static bool tokenValid();
static uint8_t old[4];
static bool oldFull = false;
static bool pause = false;   // nach vergessen(): die alten Werte stehen noch im RAM des Bus-Teils

// ---------- Schreibvorgang (vom Bus-Task mitgelesen) ----------
enum class W : uint8_t { Ruhe, Oeffnen, Lesen, Uhr, Fertig, Fehler };
static portMUX_TYPE wmux = portMUX_INITIALIZER_UNLOCKED;
static volatile W wz = W::Ruhe;
static uint8_t ziel[4], alt[4], cnt[4];
static volatile uint8_t acks = 0;
static bool abbruch = false;
static uint32_t wT0 = 0, wTSend = 0, wDoneMs = 0;
static int uhrIdx = 0;
static String wFehler;

bool busy() { W z = wz; return z == W::Oeffnen || z == W::Lesen || z == W::Uhr; }
void onAck() { if (wz == W::Oeffnen && acks < 255) acks = acks + 1; }

bool answer(uint8_t addr, uint8_t *v) {
  bool hit = false;
  portENTER_CRITICAL(&wmux);
  if (wz == W::Oeffnen && addr == 0x7F) { *v = 0x84; hit = true; }
  else if (busy() && addr >= 0x64 && addr <= 0x67) {
    int i = addr - 0x64;
    *v = wz == W::Oeffnen ? alt[i] : ziel[i];
    if (wz == W::Lesen && cnt[i] < 255) cnt[i]++;
    hit = true;
  }
  portEXIT_CRITICAL(&wmux);
  return hit;
}

void nichtGesendet(uint8_t addr) {
  portENTER_CRITICAL(&wmux);
  if (wz == W::Lesen && addr >= 0x64 && addr <= 0x67 && cnt[addr - 0x64]) cnt[addr - 0x64]--;
  portEXIT_CRITICAL(&wmux);
}

bool uhrOverride(uint8_t addr, uint8_t *v) {
  if (!busy() || addr < 0x64 || addr > 0x67) return false;
  portENTER_CRITICAL(&wmux);
  *v = wz == W::Oeffnen ? alt[addr - 0x64] : ziel[addr - 0x64];
  portEXIT_CRITICAL(&wmux);
  return true;
}

static void setW(W z) {
  portENTER_CRITICAL(&wmux);
  wz = z;
  portEXIT_CRITICAL(&wmux);
  wT0 = millis();
}
static void writeFailed(const char *t) {
  wFehler = t;
  setW(W::Fehler);
  notice::add(notice::FEHLER, "Codierung schreiben: %s", t);
}

static uint32_t stamp() { return prog::timeValid() ? (uint32_t)time(nullptr) : 0; }

void init() {
  prefs.begin("codier", false);
  if (prefs.getBytes("s", &s, sizeof(s)) != sizeof(s)) memset(&s, 0, sizeof(s));
  hasPw = prefs.getBytes("salt", salt, sizeof(salt)) == sizeof(salt) && prefs.getBytes("hash", hash, sizeof(hash)) == sizeof(hash);
}

bool backup() {
  if (s.have != 0x0F) return false;
  memcpy(s.bak, s.cur, 4);
  s.hasBak = 1;
  s.bakT = stamp();
  speicher::bytes(prefs, "s", &s, sizeof(s));
  LOGF("CODIERUNG gesichert: %02X %02X %02X %02X", s.bak[0], s.bak[1], s.bak[2], s.bak[3]);
  return true;
}

void vergessen() {
  memset(&s, 0, sizeof(s));
  dirty = false;
  pause = true;
  speicher::entferne(prefs, "s");
  LOGF("CODIERUNG und Sicherung geloescht, neu nach dem naechsten Einschalten");
}

void tick() {
  static uint32_t tLast = 0;
  uint32_t now = millis();
  writeTick();
  if (now - tLast < 1000) return;
  tLast = now;
  verifyTick();
  if (control::diagnoseAktiv() && !tokenValid()) control::endDiagnose();
  if (busy() || pause) return;
  for (int i = 0; i < 4; i++) {
    uint8_t a = 0x64 + i, c = 0, u = 0;
    bool hc = bus::cpuValue(a, &c), hu = bus::uhrValue(a, &u);
    if (!hc && !hu) continue;
    uint8_t v = bus::cpuNewer(a) ? c : u;   // jüngerer Wert gilt
    if ((s.have >> i & 1) && s.cur[i] == v) continue;
    if (!dirty) { memcpy(old, s.cur, 4); oldFull = s.have == 0x0F; }
    s.cur[i] = v;
    s.have |= 1 << i;
    dirty = true;
    tChange = now;
  }
  // erst speichern, wenn die Bytes zusammen sind (Rückleserunde der CPU ≈ 20 s)
  if (!dirty || now - tChange < 30000) return;
  dirty = false;
  s.curT = stamp();
  if (oldFull && memcmp(old, s.cur, 4) != 0)
    notice::add(notice::HINWEIS, "Codierung geaendert: %02X %02X %02X %02X -> %02X %02X %02X %02X (Byte 64-67).", old[0], old[1],
                old[2], old[3], s.cur[0], s.cur[1], s.cur[2], s.cur[3]);
  if (s.have == 0x0F && !s.hasBak) backup();   // speichert mit
  else speicher::bytes(prefs, "s", &s, sizeof(s));
}

// ---------- Schreibvorgang: Ablauf ----------
static void writeTick() {
  uint32_t now = millis(), d = now - wT0;
  if (!busy()) return;
  if (!bus::active()) {
    writeFailed(wz == W::Oeffnen ? "Steuerung unterbrochen, nichts geaendert." : "Steuerung unterbrochen. Regelung aus- und einschalten, dann vergleichen.");
    return;
  }
  if (wz == W::Oeffnen) {
    bool timeout = d > 20000;
    if (!timeout && (acks < 3 || d < 5000)) return;
    portENTER_CRITICAL(&wmux);
    if (timeout) { abbruch = true; memcpy(ziel, alt, 4); }   // keine Quittung: liest die CPU doch noch, bekommt sie die alten Werte
    memset(cnt, 0, sizeof(cnt));
    portEXIT_CRITICAL(&wmux);
    setW(W::Lesen);
  } else if (wz == W::Lesen) {
    bool all = true;
    for (uint8_t c : cnt) all = all && c >= 2;
    if (abbruch) {
      if (all || d > 40000) writeFailed("Regelung hat die Codierebene nicht bestaetigt, nichts geaendert.");
      return;
    }
    if (d > 60000) { writeFailed("Regelung hat nicht alle Werte gelesen. Regelung aus- und einschalten, dann vergleichen."); return; }
    if (!all) return;
    memcpy(s.cur, ziel, 4);
    memcpy(s.soll, ziel, 4);
    s.curT = stamp();
    s.pruef = 1;
    speicher::bytes(prefs, "s", &s, sizeof(s));
    for (int i = 0; i < 4; i++) bus::setUhr(0x64 + i, ziel[i]);   // alte Kopie darf nicht wieder als jüngster Stand gelten
    uhrIdx = 3;
    wTSend = now;
    setW(W::Uhr);
  } else {   // Uhr nachziehen: je Zyklus ein Telegramm, mitten in der langen Buspause (Zyklus 1,7 s)
    uint32_t still = bus::msSinceCpuByte();
    if (now - wTSend < 1500 || still < 200 || still > 400) return;
    uint8_t t[3] = {0x1F, (uint8_t)(0x64 + uhrIdx), ziel[uhrIdx]};
    bus::sendUhr(t, 3);
    bus::setUhr(t[1], t[2]);
    wTSend = now;
    if (--uhrIdx >= 0) return;
    wDoneMs = now;
    setW(W::Fertig);
    notice::add(notice::HINWEIS, "Codierung geschrieben: %02X %02X %02X %02X -> %02X %02X %02X %02X (Byte 64-67).", alt[0], alt[1], alt[2],
                alt[3], ziel[0], ziel[1], ziel[2], ziel[3]);
  }
}

// Nach dem Schreiben: Sendet die CPU beim nächsten Einschalten dieselben Bytes?
static void verifyTick() {
  if (s.pruef != 1 || busy()) return;
  uint8_t v[4];
  for (int i = 0; i < 4; i++)
    if (!bus::cpuValue(0x64 + i, &v[i]) || (wDoneMs && bus::cpuAgeMs(0x64 + i) >= millis() - wDoneMs)) return;
  s.pruef = memcmp(v, s.soll, 4) == 0 ? 2 : 3;
  speicher::bytes(prefs, "s", &s, sizeof(s));
  if (s.pruef == 2) notice::add(notice::HINWEIS, "Geaenderte Codierung von der Regelung bestaetigt.");
  else notice::add(notice::FEHLER, "Codierung weicht ab: geschrieben %02X %02X %02X %02X, Regelung meldet %02X %02X %02X %02X.", s.soll[0],
                   s.soll[1], s.soll[2], s.soll[3], v[0], v[1], v[2], v[3]);
}

// ---------- Passwort ----------
static String token;
static uint32_t tokenMs = 0, lockMs = 0;
static int wrong = 0;
static constexpr uint32_t TOKEN_MS = 600000, LOCK_MS = 300000;

static void pwHash(const String &pw, uint8_t out[32]) {
  mbedtls_sha256_context c;
  mbedtls_sha256_init(&c);
  memset(out, 0, 32);
  for (int r = 0; r < 2000; r++) {
    mbedtls_sha256_starts(&c, 0);
    mbedtls_sha256_update(&c, out, 32);
    mbedtls_sha256_update(&c, salt, sizeof(salt));
    mbedtls_sha256_update(&c, (const uint8_t *)pw.c_str(), pw.length());
    mbedtls_sha256_finish(&c, out);
  }
  mbedtls_sha256_free(&c);
}
static bool pwOk(const String &pw) {
  uint8_t h[32], diff = 0;
  pwHash(pw, h);
  for (int i = 0; i < 32; i++) diff |= h[i] ^ hash[i];
  return diff == 0;
}
static String checkPw(const String &pw) {   // mit Sperre nach 5 Fehlversuchen
  if (lockMs && millis() - lockMs < LOCK_MS) return "Zu viele Fehlversuche, bitte 5 Minuten warten";
  lockMs = 0;
  if (pwOk(pw)) { wrong = 0; return ""; }
  if (++wrong >= 5) {
    wrong = 0;
    lockMs = millis();
    notice::add(notice::HINWEIS, "Expertenmodus: 5 falsche Passwoerter, 5 Minuten gesperrt.");
  }
  return "Passwort falsch";
}
// Vergessen: Board stromlos machen, dann 10 min lang ohne das alte Passwort neu setzen (wer das kann, steht am Gerät)
static bool resetWindow() {   // nach dem Stromlosmachen meldet der ESP je nach Spannungsverlauf auch Unterspannung
  esp_reset_reason_t r = esp_reset_reason();
  return (r == ESP_RST_POWERON || r == ESP_RST_BROWNOUT) && esp_timer_get_time() < 600000000LL;
}

String setPassword(const String &neu, const String &altPw) {
  if (neu.length() < 8 || neu.length() > 64) return "Das Passwort braucht 8 bis 64 Zeichen";
  if (hasPw && !resetWindow()) {
    String e = checkPw(altPw);
    if (e.length()) return e;
  }
  esp_fill_random(salt, sizeof(salt));
  pwHash(neu, hash);
  hasPw = true;
  speicher::bytes(prefs, "salt", salt, sizeof(salt));
  speicher::bytes(prefs, "hash", hash, sizeof(hash));
  logout();
  notice::add(notice::HINWEIS, "Passwort fuer den Expertenmodus gesetzt.");
  return "";
}
String login(const String &pw, String *t) {
  if (!hasPw) return "Noch kein Passwort festgelegt";
  String e = checkPw(pw);
  if (e.length()) return e;
  char b[33];
  for (int i = 0; i < 4; i++) snprintf(b + 8 * i, 9, "%08lx", (unsigned long)esp_random());
  token = b;
  tokenMs = millis();
  *t = token;
  return "";
}
void logout() { token = ""; }
static bool tokenValid() { return token.length() && millis() - tokenMs <= TOKEN_MS; }
bool freigabe(const String &t) {
  if (!tokenValid() || t != token) return false;
  tokenMs = millis();
  return true;
}

String write(const String &t, const String &h) {
  if (!tokenValid() || t != token) return "Expertenmodus abgelaufen, bitte neu anmelden";
  if (busy()) return "Es laeuft schon ein Schreibvorgang";
  if (h.length() != 8) return "Codierung ungueltig";
  uint8_t n[4];
  for (int i = 0; i < 4; i++) {
    for (int k = 0; k < 2; k++)
      if (!isxdigit((unsigned char)h[2 * i + k])) return "Codierung ungueltig";
    n[i] = strtol(h.substring(2 * i, 2 * i + 2).c_str(), nullptr, 16);
  }
  if (s.have != 0x0F || dirty) return "Aktuelle Codierung noch nicht bekannt: Regelung einmal aus- und einschalten";
  if (!s.hasBak) return "Erst die aktuelle Codierung sichern";
  if (memcmp(n, s.cur, 4) == 0) return "Keine Aenderung";
  if (((n[2] ^ s.cur[2]) & 0x12) || ((n[3] ^ s.cur[3]) & 0x26)) return "Codierungen ohne Beschreibung (11, 14, 21, 22, 25) bleiben gesperrt";
  if (!bus::active()) return "Geht nur, wenn der ESP steuert (Einstellungen)";
  uint8_t u;
  if (bus::uhrValue(0x7F, &u) && (u & 0x04)) return "Codierebene ist an der Schaltuhr geoeffnet";
  if (control::stoerungBlinkt() || control::effective().s[3] >= 6) return "Nicht bei Stoerung oder in einer Diagnosestellung";
  portENTER_CRITICAL(&wmux);
  memcpy(alt, s.cur, 4);
  memcpy(ziel, n, 4);
  memset(cnt, 0, sizeof(cnt));
  acks = 0;
  abbruch = false;
  portEXIT_CRITICAL(&wmux);
  wFehler = "";
  LOGF("CODIERUNG schreiben: %02X %02X %02X %02X -> %02X %02X %02X %02X", alt[0], alt[1], alt[2], alt[3], n[0], n[1], n[2], n[3]);
  setW(W::Oeffnen);
  return "";
}

static String hexJson(const uint8_t b[4]) {
  char t[40];
  snprintf(t, sizeof(t), "[\"%02X\",\"%02X\",\"%02X\",\"%02X\"]", b[0], b[1], b[2], b[3]);
  return t;
}

bool aktuell(uint8_t out[4]) {
  memcpy(out, s.cur, 4);
  return s.have == 0x0F;
}
String json() {
  String j = "{\"aktuell\":" + (s.have == 0x0F ? hexJson(s.cur) : String("null")) + ",\"stand\":" + String(s.curT);
  j += ",\"sicherung\":" + (s.hasBak ? hexJson(s.bak) : String("null")) + ",\"gesichert\":" + String(s.bakT);
  static const char *Z[] = {"ruhe", "oeffnen", "lesen", "uhr", "fertig", "fehler"};
  int gelesen = 0;
  for (uint8_t c : cnt) gelesen += c >= 2;
  j += ",\"passwort\":" + String(hasPw ? "true" : "false") + ",\"neu_ohne_altes\":" + String(!hasPw || resetWindow() ? "true" : "false");
  j += ",\"schreiben\":\"" + String(Z[(int)wz]) + "\",\"gelesen\":" + String(gelesen) + ",\"fehler\":\"" + wFehler + "\"";
  j += ",\"pruefung\":" + String(s.pruef) + "}";
  return j;
}
}  // namespace codier
