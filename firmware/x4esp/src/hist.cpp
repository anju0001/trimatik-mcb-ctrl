#include "hist.h"
#include "bus.h"
#include "control.h"
#include "esp_partition.h"
#include "freigabe.h"
#include "log.h"
#include "notice.h"
#include "temp.h"

namespace hist {
static constexpr int NS = 6;                 // Temperaturreihen, dazu Brenner in %
static constexpr int16_t NONE = INT16_MIN;
static const char *NAMES[NS] = {"aussen", "kessel", "speicher", "mischer", "vorlauf", "ruecklauf"};
struct Row { int16_t v[NS]; int16_t brenner; };   // Zehntelgrad bzw. %

static_assert(sizeof(Row) == 14, "Row");
static Row day[720], week[672];
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

struct Series {
  Row *buf;
  int size;
  uint32_t stepMs;
  uint32_t tStart;       // Beginn des laufenden Mittelungsfensters
  uint32_t written;      // Nummer der nächsten Zeile; beginnt bei size, davor ist Platz für Zeilen aus dem Archiv
  uint32_t von;          // älteste gültige Zeile
  int32_t sum[NS + 1];
  uint16_t cnt[NS + 1];
};
static Series ser[2] = {{day, 720, 120000, 0, 720, 720, {}, {}}, {week, 672, 900000, 0, 672, 672, {}, {}}};
static uint32_t tLast = 0;

static void sample(int16_t out[NS + 1]) {
  for (int i = 0; i <= NS; i++) out[i] = NONE;
  // In den S4-Diagnosestellungen tragen 1F 3n Sollwerte, 1F 25 keinen Relaisstatus
  bool live = bus::msSinceCpuByte() < 15000 && control::effective().s[3] < 6;
  uint8_t v;
  if (live) {
    if (bus::cpuValue(0x31, &v) && v != 0xFF) out[0] = (int8_t)v * 10 / 4;   // Außen: vorzeichenbehaftet /4
    const uint8_t el[3] = {0x33, 0x35, 0x32};
    for (int i = 0; i < 3; i++)
      if (bus::cpuValue(el[i], &v) && v != 0xFF) out[1 + i] = v * 5;         // /2
    if (bus::cpuValue(0x25, &v)) out[NS] = (v & 0x01) ? 100 : 0;
  }
  float c;
  if (temp::value("vorlauf", &c)) out[4] = lroundf(c * 10);
  if (temp::value("ruecklauf", &c)) out[5] = lroundf(c * 10);
}

void tick() {
  uint32_t now = millis();
  if (now - tLast < 10000) return;
  tLast = now;
  int16_t s[NS + 1];
  sample(s);
  for (Series &r : ser) {
    for (int i = 0; i <= NS; i++)
      if (s[i] != NONE) { r.sum[i] += s[i]; r.cnt[i]++; }
    if (now - r.tStart < r.stepMs) continue;
    Row row;
    for (int i = 0; i <= NS; i++) {
      int16_t m = r.cnt[i] ? (int16_t)(r.sum[i] / r.cnt[i]) : NONE;
      if (i < NS) row.v[i] = m; else row.brenner = m;
      r.sum[i] = 0;
      r.cnt[i] = 0;
    }
    portENTER_CRITICAL(&mux);
    r.buf[r.written % r.size] = row;
    r.written++;
    r.tStart += r.stepMs;    // kein Wegdriften der Fenster
    portEXIT_CRITICAL(&mux);
  }
}

// ---------- Archiv im Flash ----------
// Ring aus Sektoren in der sonst unbenutzten Datenpartition. Hinter der Schreibstelle ist immer mindestens ein Sektor leer, daran wird sie
// nach einem Neustart wiedergefunden (unabhängig von der Uhrzeit). Updates über WLAN und USB lassen die Partition stehen.
static constexpr uint32_t SEK = 4096, ZEILE = 16, JE = SEK / ZEILE;
static constexpr time_t ZEIT_MIN = 1767225600;   // 1.1.2026: vorher ist die Uhr nicht gestellt
static const esp_partition_t *part = nullptr;
static const uint8_t *map = nullptr;
static uint32_t N = 0;                 // Sektoren
static volatile uint32_t cur = 0, frei = 0;   // Sektor der Schreibstelle, leere Sektoren dahinter
static uint32_t slot = JE;             // nächste Zeile darin, JE = voll
static uint32_t gesichert = 720;       // nächste noch nicht gesicherte Zeile von ser[0]
static bool geladen = false, vollGemeldet = false;

static uint16_t crc16(const uint8_t *d, int n) {   // CCITT, Start FFFF
  uint16_t c = 0xFFFF;
  while (n--) {
    c ^= (uint16_t)(*d++ << 8);
    for (int i = 0; i < 8; i++) c = c & 0x8000 ? (uint16_t)(c << 1 ^ 0x1021) : (uint16_t)(c << 1);
  }
  return c;
}
// 0 Zeit am Ende der 2 min (UTC, LE) | 4 sechs Temperaturen zu 12 Bit (Zehntelgrad mit Vorzeichen, 800 = keine) | 13 Brenner % (FF = keiner) | 14 CRC (BE)
static void packe(uint8_t o[ZEILE], uint32_t t, const Row &r) {
  memset(o, 0, ZEILE);
  for (int i = 0; i < 4; i++) o[i] = (uint8_t)(t >> 8 * i);
  for (int i = 0; i < NS; i++) {
    uint16_t v = (r.v[i] == NONE ? -2048 : constrain((int)r.v[i], -2047, 2047)) & 0xFFF;
    uint8_t *p = o + 4 + i / 2 * 3;
    if (i & 1) { p[1] |= v >> 8; p[2] = (uint8_t)v; }
    else { p[0] = v >> 4; p[1] = (uint8_t)(v << 4); }
  }
  o[13] = r.brenner == NONE ? 0xFF : (uint8_t)r.brenner;
  uint16_t c = crc16(o, 14);
  o[14] = c >> 8;
  o[15] = (uint8_t)c;
}
static bool entpacke(const uint8_t *o, uint32_t *t, Row *r) {
  if (crc16(o, 14) != (o[14] << 8 | o[15])) return false;
  *t = (uint32_t)o[0] | (uint32_t)o[1] << 8 | (uint32_t)o[2] << 16 | (uint32_t)o[3] << 24;
  for (int i = 0; i < NS; i++) {
    const uint8_t *p = o + 4 + i / 2 * 3;
    int v = i & 1 ? (p[1] & 15) << 8 | p[2] : p[0] << 4 | p[1] >> 4;
    if (v & 0x800) v -= 4096;
    r->v[i] = v == -2048 ? NONE : (int16_t)v;
  }
  r->brenner = o[13] == 0xFF ? NONE : o[13];
  return *t != 0xFFFFFFFF;
}
static bool leer(const uint8_t *p, uint32_t n) {
  for (; n >= 4; p += 4, n -= 4)
    if (*(const uint32_t *)p != 0xFFFFFFFF) return false;
  return true;
}
static void finde() {   // Schreibstelle suchen
  cur = N - 1;
  slot = JE;
  frei = 0;
  bool naechsterLeer = leer(map, SEK);
  for (uint32_t i = N; i--;) {
    bool l = leer(map + i * SEK, SEK);
    if (!l && naechsterLeer) {
      cur = i;
      while (slot && leer(map + i * SEK + (slot - 1) * ZEILE, ZEILE)) slot--;
      break;
    }
    naechsterLeer = l;
  }
  while (frei < N - 1 && leer(map + (cur + 1 + frei) % N * SEK, SEK)) frei = frei + 1;
}
uint32_t sektoren() { return map ? N - frei : 0; }
const uint8_t *sektor(uint32_t i) {
  uint32_t n = sektoren();
  return i < n ? map + (cur + N - n + 1 + i) % N * SEK : nullptr;
}

// Wanduhr am Ende der letzten fertigen Zeile
static int64_t ende(const Series &r, uint32_t *written) {
  portENTER_CRITICAL(&mux);
  uint32_t t = r.tStart;
  *written = r.written;
  portEXIT_CRITICAL(&mux);
  return (int64_t)time(nullptr) - (millis() - t) / 1000;
}
// RAM mit dem Verlauf vor dem Start füllen. Die Hauptschleife schreibt nur ab 'written', hier geht es um die Plätze davor.
static void lade() {
  struct Sum { int32_t s[NS + 1]; uint16_t n[NS + 1]; };
  for (Series &r : ser) {
    uint32_t w, step = r.stepMs / 1000;
    int64_t t0 = ende(r, &w);
    t0 -= (int64_t)(w - r.von) * step;                 // Ende der Zeile vor der ersten seit dem Start
    int platz = r.size - (int)(w - r.von) - 2;         // Abstand zur Schreibstelle der Hauptschleife
    if (platz <= 0) continue;
    Sum *b = (Sum *)ps_calloc(platz, sizeof(Sum));
    if (!b) continue;
    int max = 0;
    uint32_t weit = min((uint32_t)(platz * step / 120 * 5 / 4 + JE), (N - frei) * JE), p = cur * JE + slot;
    for (uint32_t i = 0; i < weit; i++) {
      p = (p ? p : N * JE) - 1;
      uint32_t t;
      Row z;
      if (!entpacke(map + p * ZEILE, &t, &z)) continue;
      int64_t d = t0 - t + (step == 120 ? 60 : 0);     // 2 min: nächstgelegene Zeile, 15 min: Mittel des Fensters
      if (d < 0 || d / step >= platz) continue;
      int k = d / step;
      for (int c = 0; c <= NS; c++) {
        int16_t v = c < NS ? z.v[c] : z.brenner;
        if (v != NONE) { b[k].s[c] += v; b[k].n[c]++; }
      }
      if (k + 1 > max) max = k + 1;
    }
    for (int k = 0; k < max; k++) {
      Row z;
      for (int c = 0; c <= NS; c++) {
        int16_t v = b[k].n[c] ? (int16_t)(b[k].s[c] / b[k].n[c]) : NONE;
        if (c < NS) z.v[c] = v; else z.brenner = v;
      }
      r.buf[(r.von - 1 - k) % r.size] = z;
    }
    free(b);
    portENTER_CRITICAL(&mux);
    r.von -= max;
    portEXIT_CRITICAL(&mux);
    LOGF("VERLAUF %d Zeilen zu %lu s aus dem Archiv", max, (unsigned long)step);
  }
}
static void schreibe(const uint8_t z[ZEILE]) {
  if (slot >= JE) {
    if (frei < 2) {   // der letzte leere Sektor markiert die Schreibstelle
      if (!vollGemeldet) notice::add(notice::HINWEIS, "Verlauf: Archiv voll, weil der ESP seit Monaten ohne Pause steuert. Nach einem Neustart des ESP geht es weiter.");
      vollGemeldet = true;
      return;
    }
    cur = (cur + 1) % N;
    frei = frei - 1;
    slot = 0;
  }
  esp_partition_write(part, cur * SEK + slot * ZEILE, z, ZEILE);   // misslungen: Die Prüfsumme sortiert die Zeile aus
  slot++;
}
// Ein Durchgang, etwa jede Sekunde. true = es gibt gleich noch etwas zu löschen
static bool pflege() {
  control::Mode m = control::mode();
  if (m == control::Mode::Arming) return false;      // Prüfimpulse nicht stören
  uint32_t ruhe = bus::msSinceCpuByte();
  bool warte = false;
  // Löschen steht beide Kerne ≈ 50 ms still: beim Mitlesen nur in der langen Pause zwischen zwei Buszyklen, sonst ordnet der Bus Antworten
  // falsch zu und die Uhrprogramme würden falsch gelernt. Höchstens ein Sektor je Sekunde, nicht in der Probezeit (Verbindungsaufbau).
  static uint32_t tErase = 0;
  if (m != control::Mode::Active && !bus::active() && frei < N / 2 && !freigabe::offen() && millis() - tErase >= 1000) {
    uint32_t s = (cur + 1 + frei) % N;
    bool l = leer(map + s * SEK, SEK);
    if (l || (ruhe >= 100 && ruhe <= 500) || ruhe > 15000) {
      tErase = millis();
      if (l || esp_partition_erase_range(part, s * SEK, SEK) == ESP_OK) {
        frei = frei + 1;
        vollGemeldet = false;
      }
      return false;
    }
    warte = true;   // bald noch einmal nachsehen; gespeichert wird trotzdem
  }
  if (time(nullptr) < ZEIT_MIN) return warte;
  if (!geladen) {
    lade();
    geladen = true;
  }
  uint32_t w;
  int64_t t = ende(ser[0], &w);
  if (w == gesichert) return warte;
  if (w - gesichert > 700) gesichert = w - 700;
  if (bus::active() && (ruhe < 15 || ruhe > 400)) return true;   // gleich nach einem Telegramm ist die nächste Abfrage am weitesten weg
  Row r;
  portENTER_CRITICAL(&mux);
  r = day[gesichert % 720];
  portEXIT_CRITICAL(&mux);
  uint8_t z[ZEILE];
  packe(z, (uint32_t)(t - (int64_t)(w - 1 - gesichert) * 120), r);
  schreibe(z);
  gesichert++;
  return gesichert != w;
}
static void task(void *) {
  finde();
  LOGF("VERLAUF Archiv: %lu von %lu Sektoren belegt", (unsigned long)sektoren(), (unsigned long)N);
  for (;;) vTaskDelay(pdMS_TO_TICKS(pflege() ? 20 : 1000));
}
void init() {
  part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  esp_partition_mmap_handle_t h;
  const void *p;
  if (!part || part->size < 8 * SEK || esp_partition_mmap(part, 0, part->size, ESP_PARTITION_MMAP_DATA, &p, &h) != ESP_OK) {
    LOGF("VERLAUF ohne Archiv (keine Partition)");
    return;
  }
  N = part->size / SEK;
  frei = N;   // bis finde() fertig ist: nichts zu exportieren
  map = (const uint8_t *)p;
  xTaskCreatePinnedToCore(task, "hist", 4096, nullptr, 1, nullptr, 0);
}

static void num(String &j, int16_t v, bool tenth) {
  if (v == NONE) { j += "null"; return; }
  if (!tenth) { j += v; return; }
  if (v < 0) { j += '-'; v = -v; }
  j += v / 10;
  j += '.';
  j += v % 10;
}

String json(bool wk) {
  Series &r = ser[wk ? 1 : 0];
  portENTER_CRITICAL(&mux);
  uint32_t end = r.written, t = r.tStart, von = r.von;
  portEXIT_CRITICAL(&mux);
  uint32_t n = min(end - von, (uint32_t)r.size);
  String j;
  j.reserve(200 + n * 44);
  j += "{\"schritt_s\":" + String(r.stepMs / 1000) + ",\"alter_s\":" + String((millis() - t) / 1000) + ",\"reihen\":[";
  for (const char *nm : NAMES) j += String("\"") + nm + "\",";
  j += String("\"brenner\"],\"archiv\":") + sektoren() + ",\"werte\":[";
  for (uint32_t i = end - n; i != end; i++) {   // älteste zuerst
    Row row;
    portENTER_CRITICAL(&mux);
    row = r.buf[i % r.size];
    portEXIT_CRITICAL(&mux);
    if (i != end - n) j += ',';
    j += '[';
    for (int k = 0; k < NS; k++) { num(j, row.v[k], true); j += ','; }
    num(j, row.brenner, false);
    j += ']';
  }
  return j + "]}";
}
}  // namespace hist
