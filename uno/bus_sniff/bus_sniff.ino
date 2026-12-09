// Bus-Mitleser Trimatik A/B: 1200 Bd 8E1, beide Leitungen gleichzeitig, nur lesend (Eingänge ohne Pull-up).
// A4 = B (X4-9, CPU sendet), A5 = A (X4-10, Schaltuhr antwortet), GND an X4-5.
// Ausgabe 115200: "<ms> B XX" / "<ms> A XX" (XX? = Paritäts-/Stoppfehler). Alle anderen Pins bleiben Eingang.
#include <avr/interrupt.h>
const uint8_t OS = 8;                       // Überabtastung -> 9600 Hz Timer
struct Rx { uint8_t st, cnt, bit, par; uint16_t sh; };
volatile Rx rx[2];
volatile uint8_t q[128]; volatile uint8_t qh = 0, qt = 0; volatile uint32_t qtime[64];
static inline void push(uint8_t ch, uint8_t v, uint8_t ok) {
  uint8_t n = (qh + 1) & 63; if (n == qt) return;
  q[qh * 2] = (ch << 1) | ok; q[qh * 2 + 1] = v; qtime[qh] = millis(); qh = n;
}
ISR(TIMER2_COMPA_vect) {
  uint8_t pins = PINC;                       // A4 = PC4, A5 = PC5
  for (uint8_t c = 0; c < 2; c++) {
    uint8_t lvl = (pins >> (4 + c)) & 1;
    volatile Rx &r = rx[c];
    if (r.st == 0) { if (!lvl) { r.st = 1; r.cnt = OS / 2; } continue; }
    if (r.st == 3) { if (lvl) r.st = 0; continue; }       // Rahmenfehler: auf Ruhepegel warten
    if (--r.cnt) continue;
    r.cnt = OS;
    if (r.st == 1) { if (lvl) r.st = 0; else { r.st = 2; r.bit = 0; r.sh = 0; r.par = 0; } continue; }
    if (r.bit < 8) { r.sh |= (uint16_t)lvl << r.bit; r.par ^= lvl; r.bit++; }
    else if (r.bit == 8) { r.par ^= lvl; r.bit++; }
    else { push(c, r.sh, (r.par == 0 && lvl) ? 1 : 0); r.st = lvl ? 0 : 3; }
  }
}
void setup() {
  for (uint8_t p = 2; p <= 19; p++) pinMode(p, INPUT);
  Serial.begin(115200);
  cli(); TCCR2A = _BV(WGM21); TCCR2B = _BV(CS21); OCR2A = 207; TIMSK2 = _BV(OCIE2A); sei();  // 16 MHz/8/208 = 9615 Hz
  Serial.println(F("# bus_sniff bereit: A4=B(X4-9) A5=A(X4-10)"));
}
void loop() {
  while (qt != qh) {
    uint8_t f = q[qt * 2], v = q[qt * 2 + 1]; uint32_t t = qtime[qt]; qt = (qt + 1) & 63;
    Serial.print(t); Serial.print((f >> 1) ? F(" A ") : F(" B "));
    if (v < 16) Serial.print('0'); Serial.print(v, HEX); if (!(f & 1)) Serial.print('?'); Serial.println();
  }
}
