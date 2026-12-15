// DS18B20 Original/Fälschung-Check (Uno, ohne Bibliothek). Ein Fühler zur Zeit.
// Anschluss: VDD -> 5V, GND -> GND, DQ -> D2, 4,7 kΩ zwischen D2 und 5V. Nicht parasitär.
// Bei jedem neu erkannten ROM-Code: Power-on-Scratchpad, Wandlungszeit 12 bit, Scratchpad danach, 3 Messungen.
const uint8_t PIN = 2;

// D2 = PD2, direkte Portzugriffe (digitalWrite ist für die 15-µs-Lesefenster zu langsam)
void low()  { PORTD &= ~_BV(2); DDRD |= _BV(2); }
void rel()  { DDRD &= ~_BV(2); }
#define RD() (PIND & _BV(2))
bool reset() {
  noInterrupts(); low(); delayMicroseconds(480); rel(); delayMicroseconds(70);
  bool p = !RD(); interrupts(); delayMicroseconds(410); return p;
}
void wbit(bool b) {
  noInterrupts(); low();
  if (b) { delayMicroseconds(6); rel(); delayMicroseconds(64); }
  else   { delayMicroseconds(60); rel(); delayMicroseconds(10); }
  interrupts();
}
bool rbit() {
  noInterrupts(); low(); delayMicroseconds(2); rel(); delayMicroseconds(9);
  bool b = RD(); interrupts(); delayMicroseconds(55); return b;
}
void wbyte(uint8_t v) { for (uint8_t i = 0; i < 8; i++) wbit(v >> i & 1); }
uint8_t rbyte() { uint8_t v = 0; for (uint8_t i = 0; i < 8; i++) if (rbit()) v |= 1 << i; return v; }
uint8_t crc8(const uint8_t *d, uint8_t n) {
  uint8_t c = 0;
  while (n--) { uint8_t b = *d++; for (uint8_t i = 0; i < 8; i++) { uint8_t m = (c ^ b) & 1; c >>= 1; if (m) c ^= 0x8C; b >>= 1; } }
  return c;
}
void hex(const uint8_t *d, uint8_t n) {
  for (uint8_t i = 0; i < n; i++) { if (d[i] < 16) Serial.print('0'); Serial.print(d[i], HEX); Serial.print(i + 1 < n ? '-' : ' '); }
}
bool readRom(uint8_t *r) { if (!reset()) return false; wbyte(0x33); for (uint8_t i = 0; i < 8; i++) r[i] = rbyte(); return true; }
bool readSp(uint8_t *s) {
  if (!reset()) return false; wbyte(0xCC); wbyte(0xBE);
  for (uint8_t i = 0; i < 9; i++) s[i] = rbyte();
  return crc8(s, 8) == s[8];
}
void printSp(const char *t, uint8_t *s) {
  bool ok = crc8(s, 8) == s[8];
  int16_t raw = s[0] | s[1] << 8;
  Serial.print(t); hex(s, 9); Serial.print(ok ? "CRC ok " : "CRC FALSCH ");
  Serial.print("T="); Serial.print(raw / 16.0, 4); Serial.print(" C  TH="); Serial.print(s[2], HEX);
  Serial.print(" TL="); Serial.print(s[3], HEX); Serial.print(" CFG="); Serial.print(s[4], HEX);
  Serial.print(" res5="); Serial.print(s[5], HEX); Serial.print(" res6="); Serial.print(s[6], HEX);
  Serial.print(" (16-(T&15)="); Serial.print(16 - (s[0] & 15), HEX); Serial.print(") res7="); Serial.println(s[7], HEX);
}
long convert() {   // Convert T, 1,2 s lang Lese-Slots: Nullen (= busy) zählen; Rückgabe = letzte Null in ms (0 = nie busy)
  if (!reset()) return -2; wbyte(0xCC); wbyte(0x44);
  unsigned long t0 = micros(), first = 0, lastz = 0; long n = 0, zeros = 0;
  while (micros() - t0 < 1200000UL) {
    n++;
    if (!rbit()) { zeros++; lastz = micros() - t0; if (!first) first = lastz; }
  }
  Serial.print(F("[Slots ")); Serial.print(n); Serial.print(F(", busy-Nullen ")); Serial.print(zeros);
  Serial.print(F(", erste ")); Serial.print(first / 1000.0, 1); Serial.print(F(" ms, letzte ")); Serial.print(lastz / 1000.0, 1);
  Serial.print(F(" ms] "));
  return lastz / 1000;
}
uint8_t last[8];

void setup() { Serial.begin(115200); Serial.println(F("# ds18b20_check bereit: DQ an D2, 4k7 nach 5V")); }

void loop() {
  uint8_t r[8], s[9];
  if (!readRom(r)) { if (last[0]) { Serial.println(F("# kein Fuehler")); memset(last, 0, 8); } delay(300); return; }
  if (!memcmp(r, last, 8)) { delay(500); return; }
  delay(50);
  if (!readRom(r) || crc8(r, 7) != r[7]) { Serial.print(F("# ROM-CRC falsch/instabil: ")); hex(r, 8); Serial.println(); delay(500); return; }
  memcpy(last, r, 8);
  Serial.println(F("=================================================="));
  Serial.print(F("ROM ")); hex(r, 8); Serial.print(F(" Familie ")); Serial.println(r[0], HEX);
  // Versorgung (B4): 1 = extern
  reset(); wbyte(0xCC); wbyte(0xB4); Serial.print(F("Versorgung extern: ")); Serial.println(rbit());
  if (readSp(s) || true) printSp("SP Power-on: ", s);
  // auf 12 bit setzen (TH/TL beibehalten), nicht ins EEPROM kopieren
  reset(); wbyte(0xCC); wbyte(0x4E); wbyte(s[2]); wbyte(s[3]); wbyte(0x7F);
  for (uint8_t i = 0; i < 5; i++) {
    long ms = convert();
    Serial.print(F("Wandlung 12 bit: ")); Serial.print(ms); Serial.println(F(" ms"));
    readSp(s); printSp("SP danach:   ", s);
  }
  // 9 bit: Wandlungszeit
  reset(); wbyte(0xCC); wbyte(0x4E); wbyte(s[2]); wbyte(s[3]); wbyte(0x1F);
  long ms = convert(); Serial.print(F("Wandlung 9 bit: ")); Serial.print(ms); Serial.println(F(" ms"));
  readSp(s); printSp("SP 9 bit:    ", s);
  reset(); wbyte(0xCC); wbyte(0xB8);   // Recall EEPROM -> Konfiguration wie gespeichert
  delay(20); readSp(s); printSp("SP Recall E2: ", s);
  Serial.println(F("# fertig - naechsten Fuehler anschliessen"));
}
