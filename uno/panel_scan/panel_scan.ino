// Panel-Scanner fuer das Trimatik-Bedienfeld (16-pol. Flachkabel X3)
// Arduino Uno, 115200 Bd. Panel NUR am Uno, NICHT an der Trimatik!
//
// Verdrahtung Panel-Pin -> Uno:
//   1..12 -> D2..D13,  13..16 -> A0..A3   (D0/D1 = USB-Seriell, A4/A5 frei)
//   D13 traegt die Board-LED; der Ruhetest beim Start meldet, falls sie den Pin runterzieht.
//
// Messprinzip: immer genau EIN Pin aktiv LOW, alle anderen INPUT_PULLUP
// (kein Kurzschluss moeglich). Wer dabei LOW liest, ist verbunden.
// Ausgabe nur bei Aenderung, wenn der Zustand 400 ms stabil ist:
//   "3-9"  = Verbindung in beide Richtungen (Kontakt)
//   "9>3"  = nur in eine Richtung: Diode/LED, Anode Pin 9, Kathode Pin 3
// Eingabe im seriellen Monitor (Zeile + Enter) erscheint als "# ..." im Log,
// z. B. "S1 Start 20 Grad". "r" gibt den aktuellen Zustand erneut aus.
// "L 9 3" = Halten: Pin 9 Pull-up (~85 uA), Pin 3 LOW, Rest hochohmig, Scan pausiert.
//          Eine LED Anode 9 / Kathode 3 glimmt dann schwach. Jede weitere Zeile beendet das Halten.
// "P <16 Zeichen>" = Pins 1..16 frei setzen: L = LOW-Ausgang, U = Pull-up, Z = hochohmig
//          (kein HIGH-Ausgang moeglich). Gibt danach alle Pins als 0/1 aus und haelt die Einstellung.

const uint8_t P[16] = {2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, A0, A1, A2, A3};
const uint16_t STABLE_MS = 400;

uint16_t cur[16], last[16], shown[16];
unsigned long since = 0;
uint16_t nr = 0;
bool hold = false;

void allPullup() {
  for (uint8_t i = 0; i < 16; i++) pinMode(P[i], INPUT_PULLUP);
}

void scan(uint16_t *m) {
  for (uint8_t i = 0; i < 16; i++) {
    allPullup();
    pinMode(P[i], OUTPUT);
    digitalWrite(P[i], LOW);
    delayMicroseconds(300);
    uint16_t v = 0;
    for (uint8_t j = 0; j < 16; j++) {
      if (j == i) continue;
      // 3x lesen, nur sicheres LOW zaehlt
      if (!digitalRead(P[j]) && !digitalRead(P[j]) && !digitalRead(P[j])) v |= (1u << j);
    }
    m[i] = v;
  }
  allPullup();
}

bool same(const uint16_t *a, const uint16_t *b) {
  for (uint8_t i = 0; i < 16; i++) if (a[i] != b[i]) return false;
  return true;
}

void show(const uint16_t *m) {
  Serial.print(F("Z "));
  Serial.print(nr++);
  Serial.print(F(" t="));
  Serial.print(millis());
  Serial.print(F(" :"));
  bool any = false;
  for (uint8_t i = 0; i < 16; i++) {
    for (uint8_t j = i + 1; j < 16; j++) {
      bool ij = m[i] & (1u << j);  // i LOW zieht j -> Strom j->i
      bool ji = m[j] & (1u << i);
      if (!ij && !ji) continue;
      any = true;
      Serial.print(' ');
      if (ij && ji) { Serial.print(i + 1); Serial.print('-'); Serial.print(j + 1); }
      else if (ij)  { Serial.print(j + 1); Serial.print('>'); Serial.print(i + 1); }
      else          { Serial.print(i + 1); Serial.print('>'); Serial.print(j + 1); }
    }
  }
  if (!any) Serial.print(F(" (keine)"));
  Serial.println();
  memcpy(shown, m, sizeof(shown));
}

void setup() {
  Serial.begin(115200);
  allPullup();
  Serial.println(F("# panel_scan v2  Pins 1-12=D2-D13, 13-16=A0-A3"));
  // Ruhetest: nur Pull-ups, kein Pin aktiv. LOW hier = Pin wird von aussen gezogen.
  delay(5);
  Serial.print(F("# Ruhetest LOW ohne Treiber:"));
  bool idle = false;
  for (uint8_t i = 0; i < 16; i++)
    if (!digitalRead(P[i])) { Serial.print(' '); Serial.print(i + 1); idle = true; }
  Serial.println(idle ? "" : " keine");
  scan(last);
  since = millis();
  memset(shown, 0xFF, sizeof(shown));  // erzwingt erste Ausgabe
}

void loop() {
  static char buf[64];
  static uint8_t n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (n) {
        buf[n] = 0;
        int a, k;
        if (hold) { hold = false; allPullup(); Serial.println(F("# Halten beendet")); }
        if (n == 1 && buf[0] == 'r') show(last);
        else if (buf[0] == 'L' && sscanf(buf + 1, "%d %d", &a, &k) == 2 &&
                 a >= 1 && a <= 16 && k >= 1 && k <= 16 && a != k) {
          for (uint8_t i = 0; i < 16; i++) pinMode(P[i], INPUT);
          pinMode(P[a - 1], INPUT_PULLUP);
          pinMode(P[k - 1], OUTPUT);
          digitalWrite(P[k - 1], LOW);
          hold = true;
          Serial.print(F("# Halten: Anode ")); Serial.print(a);
          Serial.print(F(" Kathode ")); Serial.println(k);
        }
        else if (buf[0] == 'P' && n == 18 && buf[1] == ' ') {
          bool ok = true;
          for (uint8_t i = 0; i < 16; i++) { char c = buf[2 + i]; if (c != 'L' && c != 'U' && c != 'Z') ok = false; }
          if (!ok) Serial.println(F("# P: nur L/U/Z erlaubt"));
          else {
            for (uint8_t i = 0; i < 16; i++) {
              char c = buf[2 + i];
              if (c == 'L') { pinMode(P[i], OUTPUT); digitalWrite(P[i], LOW); }
              else pinMode(P[i], c == 'U' ? INPUT_PULLUP : INPUT);
            }
            delay(2);
            Serial.print(F("# P ")); Serial.print(buf + 2); Serial.print(F(" -> "));
            for (uint8_t i = 0; i < 16; i++) Serial.print(digitalRead(P[i]) ? '1' : '0');
            Serial.println();
            hold = true;
          }
        }
        else { Serial.print(F("# ")); Serial.println(buf); }
        n = 0;
      }
    } else if (n < sizeof(buf) - 1) buf[n++] = c;
  }

  if (hold) return;
  scan(cur);
  if (!same(cur, last)) {
    memcpy(last, cur, sizeof(last));
    since = millis();
  } else if (millis() - since >= STABLE_MS && !same(last, shown)) {
    show(last);
  }
}
