// Schaltuhr-Emulator Trimatik A/B (Uno) – Prüfstand für Antwortzeit und Fehlerverhalten der CPU.
// VORHER DIE ECHTE SCHALTUHR ABZIEHEN (sonst antworten zwei Geräte auf A).
//
// Anschluss:  X4-5 GND  -> Uno GND
//             X4-9 B    -> A4 (Eingang, ohne Pull-up; CPU sendet)
//             X4-10 A   -> Kollektor BC547, Emitter GND, Basis über 10 kΩ an A5 (A5 HIGH = A LOW)
//             X4-19 LED grün -> A2, X4-20 LED rot -> A3 (je über 1 kΩ; 5-V-Pegel, statisch; NICHT X4-18 = 23 V!)
//             -> Ausgabe "<ms> LED g r" bei jeder Änderung (Störung = grün/rot blinken im Wechsel)
// Bus: 1200 Bd 8E1, LSB zuerst, open collector, Ruhe HIGH.
//
// Antwortet nur auf:  0F 7F -> 80 (Uhr da, Normalbetrieb; 84 = Codierebene wird NIE gesendet)
//                     0F 45 -> Kanalbyte (Befehl k)
//                     0F 6x -> nur mit Codierbytes, die die CPU vorher selbst per 1F 6x gesendet hat
//
// Befehle über USB (115200 Bd, Zeile mit Enter abschließen):
//   d <ms>    Antwortverzögerung nach dem Stoppbit der Abfrage, z. B. "d 0.3", "d 5", "d 40" (max. 100)
//   k <hex>   Kanalbyte für 0F 45, z. B. "k 11" (HK A ein), "k 0" (alles aus), "k ff"
//   n <N>     jede N-te Antwort weglassen (0 = aus)
//   p <N>     jede N-te Antwort mit falscher Parität (0 = aus)
//   x         alle Antworten aus/ein (Uhr "abgezogen") – Zeitpunkt notieren, bis die LEDs blinken
//   ?         Einstellungen anzeigen
// Ausgabe: "<ms> B XX" = CPU, "<ms> A> XX" = eigene Antwort, "<ms> A- XX" = weggelassen, "A~" = Parität falsch.
#include <avr/interrupt.h>

const uint8_t OS = 8;                                 // 8-fache Überabtastung: 9615 Hz, 1 Tick = 104 µs
// --- Empfang B ---
volatile uint8_t rst = 0, rcnt = 0, rbit = 0, rpar = 0; volatile uint16_t rsh = 0;
// --- Parser / Antwort ---
volatile uint8_t need = 0, hdr = 0;                   // erwartete Restbytes der laufenden Meldung
volatile uint16_t gapTicks = 0;                        // Ticks seit dem letzten empfangenen Byte
volatile uint8_t code6x[4]; volatile uint8_t code6xOk = 0;   // Codierbytes 64..67 aus 1F 6x
volatile uint8_t pending6x = 0;                       // 1F 6x: nächstes Byte ist der Wert
// --- Senden A ---
volatile uint16_t txWait = 0;                         // Ticks bis zum Sendestart (0 = nichts geplant)
volatile uint8_t txByte = 0, txBadPar = 0;
volatile uint8_t tst = 0, tcnt = 0, tbit = 0; volatile uint16_t tframe = 0;
// --- Einstellungen ---
volatile uint16_t delayTicks = 3;                     // 0,3 ms
volatile uint8_t kanal = 0x11, dropN = 0, parN = 0, silent = 0;
volatile uint16_t answerNo = 0;
// --- Log-Ringpuffer ---
struct Ev { uint8_t typ, v; uint32_t t; };            // typ: 0 B ok, 1 B Fehler, 2 A gesendet, 3 A weggelassen, 4 A Parität falsch, 5 0F 6x ohne Wert, 6 LED
volatile uint8_t ledPrev = 0xFF; volatile uint8_t ledCnt = 0;
volatile Ev evq[64]; volatile uint8_t eh = 0, et = 0;
static inline void ev(uint8_t typ, uint8_t v) {
  uint8_t n = (eh + 1) & 63; if (n == et) return;
  evq[eh].typ = typ; evq[eh].v = v; evq[eh].t = millis(); eh = n;
}

static inline void planAnswer(uint8_t v) {
  answerNo++;
  if (silent) { ev(3, v); return; }
  if (dropN && (answerNo % dropN) == 0) { ev(3, v); return; }
  txByte = v; txBadPar = (parN && (answerNo % parN) == 0);
  txWait = delayTicks ? delayTicks : 1;
}

static inline void gotByte(uint8_t v) {
  if (gapTicks > 240) need = 0;                       // > 25 ms Pause: neue Meldung
  gapTicks = 0;
  if (pending6x) { code6x[pending6x - 1] = v; code6xOk |= 1 << (pending6x - 1); pending6x = 0; need = 0; return; }
  if (need == 0) {                                    // Kopfbyte
    hdr = v;
    if (v == 0x0F) need = 1;
    else if (v == 0x1F || v == 0x3F || v == 0x5F) need = 2;
    return;
  }
  if (hdr == 0x0F) {                                  // Abfrage an die Uhr
    need = 0;
    if (v == 0x7F) planAnswer(0x80);
    else if (v == 0x45) planAnswer(kanal);
    else if (v >= 0x64 && v <= 0x67) {
      uint8_t i = v - 0x64;
      if (code6xOk & (1 << i)) planAnswer(code6x[i]); else ev(5, v);
    }
    return;
  }
  // 1F/3F/5F xx vv
  if (need == 2) { need = 1; if (hdr == 0x1F && v >= 0x64 && v <= 0x67) pending6x = v - 0x64 + 1; return; }
  need = 0;
}

ISR(TIMER2_COMPA_vect) {
  // ---- Senden auf A (A5 = PC5, HIGH zieht A auf LOW) ----
  if (tst) {
    if (--tcnt == 0) {
      tcnt = OS;
      if (tbit >= 11) { tst = 0; PORTC &= ~_BV(5); ev(txBadPar ? 4 : 2, txByte); }
      else { if ((tframe >> tbit) & 1) PORTC &= ~_BV(5); else PORTC |= _BV(5); tbit++; }
    }
  } else if (txWait && --txWait == 0) {
    uint8_t p = 0; for (uint8_t i = 0; i < 8; i++) p ^= (txByte >> i) & 1;
    if (txBadPar) p ^= 1;
    tframe = ((uint16_t)txByte << 1) | ((uint16_t)p << 9) | (1u << 10);   // Start 0, 8 Daten, Parität gerade, Stopp 1
    tbit = 0; tcnt = 1; tst = 1;
  }
  // ---- LED-Leitungen (A2 = PC2 grün, A3 = PC3 rot), ca. 1 kHz, Änderung nach 3 gleichen Proben ----
  uint8_t pc = PINC;
  if (++ledCnt >= 10) {
    ledCnt = 0;
    static uint8_t cand = 0xFF, same = 0;
    uint8_t led = (pc >> 2) & 3;
    if (led != cand) { cand = led; same = 0; }
    else if (same < 3 && ++same == 3 && led != ledPrev) { ledPrev = led; ev(6, led); }
  }
  // ---- Empfang B (A4 = PC4) ----
  if (gapTicks < 60000) gapTicks++;
  uint8_t lvl = (pc >> 4) & 1;
  if (rst == 0) { if (!lvl) { rst = 1; rcnt = OS / 2; } return; }
  if (rst == 3) { if (lvl) rst = 0; return; }         // Break/Rahmenfehler: auf Ruhe warten
  if (--rcnt) return;
  rcnt = OS;
  if (rst == 1) { if (lvl) rst = 0; else { rst = 2; rbit = 0; rsh = 0; rpar = 0; } return; }
  if (rbit < 8) { rsh |= (uint16_t)lvl << rbit; rpar ^= lvl; rbit++; }
  else if (rbit == 8) { rpar ^= lvl; rbit++; }
  else {
    uint8_t ok = (rpar == 0 && lvl);
    ev(ok ? 0 : 1, rsh);
    if (ok) gotByte(rsh); else { need = 0; pending6x = 0; }
    rst = lvl ? 0 : 3;
  }
}

void show() {
  Serial.print(F("# Verzoegerung ")); Serial.print(delayTicks * 0.104, 1);
  Serial.print(F(" ms | Kanal ")); Serial.print(kanal, HEX);
  Serial.print(F(" | weglassen jede ")); Serial.print(dropN);
  Serial.print(F(" | Paritaet falsch jede ")); Serial.print(parN);
  Serial.print(silent ? F(" | STUMM") : F(" | aktiv"));
  Serial.print(F(" | Codierung bekannt 0x")); Serial.println(code6xOk, HEX);
}

void setup() {
  for (uint8_t p = 2; p <= 19; p++) pinMode(p, INPUT);
  PORTC &= ~_BV(5); DDRC |= _BV(5);                   // A5 Ausgang LOW = A frei
  Serial.begin(115200);
  Serial.setTimeout(200);
  cli(); TCCR2A = _BV(WGM21); TCCR2B = _BV(CS21); OCR2A = 207; TIMSK2 = _BV(OCIE2A); sei();
  Serial.println(F("# bus_emu bereit: A4 = B (X4-9), A5 -> BC547 -> A (X4-10). Schaltuhr abgezogen?"));
  show();
}

void loop() {
  while (et != eh) {
    uint8_t typ = evq[et].typ, v = evq[et].v; uint32_t t = evq[et].t; et = (et + 1) & 63;
    Serial.print(t);
    switch (typ) {
      case 0: case 1: Serial.print(F(" B ")); break;
      case 2: Serial.print(F(" A> ")); break;
      case 3: Serial.print(F(" A- ")); break;
      case 4: Serial.print(F(" A~ ")); break;
      case 6: Serial.print(F(" LED ")); Serial.print(v & 1); Serial.print(' '); Serial.println((v >> 1) & 1); continue;
      default: Serial.print(F(" ?6x ohne Codierwert ")); break;
    }
    if (v < 16) Serial.print('0'); Serial.print(v, HEX);
    if (typ == 1) Serial.print('?');
    Serial.println();
  }
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'd') { float ms = Serial.parseFloat(); if (ms < 0) ms = 0; if (ms > 100) ms = 100;
                    uint16_t t = (uint16_t)(ms / 0.104 + 0.5); cli(); delayTicks = t; sei(); show(); }
    else if (c == 'k') { while (Serial.peek() == ' ') Serial.read();
                         String s = Serial.readStringUntil('\n'); kanal = (uint8_t)strtol(s.c_str(), 0, 16); show(); }
    else if (c == 'n') { dropN = (uint8_t)Serial.parseInt(); show(); }
    else if (c == 'p') { parN = (uint8_t)Serial.parseInt(); show(); }
    else if (c == 'x') { silent = !silent; Serial.print(millis()); Serial.println(silent ? F(" # Antworten AUS") : F(" # Antworten EIN")); }
    else if (c == '?') show();
  }
}
