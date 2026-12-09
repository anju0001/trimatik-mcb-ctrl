# ESP32-S3 als Bedienfeld-Ersatz – Schaltplan-Entwurf v3 (Stand 4.12.2026)

Vorgänger (Optokoppler parallel zum Panel): backup/esp32_x3_schaltplan_v2_parallel.md

## Prinzip
- Das Original-Bedienfeld wird vom X3 der Platine 7458366 abgezogen und hängt nur noch am ESP.
- Der ESP steckt per 16-pol. IDC-Kabel auf X3 und bildet die 6 Drehschalter mit 24 potentialfreien
  Optokoppler-Kontakten nach (statisch, kein Timing). Die LED-Ausgänge der Trimatik treiben PC817.
- Die Schaltuhr wird gezogen; der ESP sitzt im 3D-gedruckten Einsatz an ihrer Stelle (X1) und
  beantwortet die A/B-Abfragen (0F 7F -> 80, 0F 45 -> Kanalbits).
- Board: ESP32-S3-DevKitC-1 N16R8 (35–37 vom PSRAM belegt). Display separat am SPI.

```
 USB-C 5V ─► ESP32-S3 ──SPI 11/12──┬──► TFT (CS 10, DC 9, BL 14)
                │                  └──► 4× 74HC595 (RCLK 8, /OE 18) ─► U2–U4: 6× PC847 ═► X3 (Trimatik)
                │                                                   └► U5: Panel-LEDs
                ├── 4,5,6,7,15,13 / 1,2,42,41 ── Original-Bedienfeld (abtasten)
                ├── 40, 39 ◄── 2× PC817 ◄── LED-Leitungen X3 (Trimatik)
                └── 17 TX / 16 RX / 21 SEL ── BC547 / Teiler ── X1: A(3), B(6), SEL(2), GND(5)
```

## GPIO-Belegung
| GPIO | Funktion | Bemerkung |
|---|---|---|
| 11 | SPI MOSI = 595 SER | geteilt mit Display |
| 12 | SPI SCLK = 595 SRCLK | geteilt mit Display |
| 10 | TFT CS | |
| 9 | TFT DC | TFT RST an EN oder RC |
| 14 | TFT Hintergrundlicht (PWM) | |
| 8 | 595 RCLK (Latch, alle) | |
| 18 | 595 /OE (alle) | 10 kΩ Pull-up nach 3V3: beim Booten alle Kontakte offen |
| 17 | UART1 TX -> A | TX invertiert (uart_set_line_inverse), treibt BC547 |
| 16 | UART1 RX <- B | Teiler 10k/10k |
| 21 | SEL 4/2 | Funktion nach Messung; vorgesehen: BC547 wie bei A |
| 4, 5, 6, 7, 15, 13 | Panel C1…C6 (Schalterleitungen) | je 1 kΩ Reihenwiderstand; aktiv = Low, inaktiv = Eingang (hochohmig) |
| 1, 2, 42, 41 | Panel D0…D3 (Bit-Leitungen) | interne Pull-ups, Low = Kontakt zu |
| 40 | LED grün (Absenk/Abschalt) aus Trimatik | PC817, interner Pull-up, Low = LED an |
| 39 | LED rot (WW-Bereitung) aus Trimatik | dito |
| 38, 47 | frei (Drehgeber) | 38 ist bei manchen Board-Versionen die RGB-LED |
| 43, 44 | frei, wenn Konsole über die native USB-Buchse | |
Nicht benutzen: 0, 3, 45, 46 (Strapping), 19/20 (USB), 35–37 (PSRAM), 48 (RGB-LED).

## 595-Kette
Reihenfolge: ESP -> U2 SER, U2 Q7' -> U3 SER -> U4 -> U5. Je Schreibvorgang 4 Byte per SPI (Display-CS
inaktiv), erstes Byte landet in U5, dann RCLK-Puls. Display-Verkehr schiebt Müll durch, ändert aber ohne
RCLK keine Ausgänge -> vor jedem Latch immer alle 32 Bit neu schieben.
/MR fest an 3V3, VCC 3V3, je 100 nF.

| 595 | Q0–Q3 | Q4–Q7 |
|---|---|---|
| U2 | OK1 = Schalter 1: D0…D3 | OK2 = Schalter 2 |
| U3 | OK3 = Schalter 3 | OK4 = Schalter 4 |
| U4 | OK5 = Schalter 5 | OK6 = Schalter 6 |
| U5 | Q0 Panel-LED grün, Q1 Panel-LED rot | Q2–Q7 frei |

## Teilschaltungen
### Koppelpunkt (24×)
```
 595 Qx ──[1 kΩ]──► LED (PC847-Kanal) ──► GND(ESP)        ≈ 2 mA
 Dj (X3, Bit-Leitung) ── C ┤PC847├ E ──►|── Cn (X3, Schalterleitung)   BAT43, Anode an E
```
Richtung (welche Leitung aktiv nach unten gezogen wird) und ob die Diode nötig ist: nach X3-Messung.
Kollektor an die hochgezogene Leitung, Diodenkathode an die aktiv gezogene.

### LED-Erkennung (2×)
```
 X3 LED+ ──[R_L]──► LED (PC817) ──► X3 LED−        R_L = wie Original-Vorwiderstand (falls im Panel)
 GPIO40 ── C ┤PC817├ E ── GND(ESP)                  interner Pull-up, Low = LED an
```

### Schaltuhr-Stufe
```
 GPIO17 ──[1 kΩ]──┬── B  BC547   C ── A (X1-3)          TX invertiert: Ruhe = Transistor aus = A high
               [100k]            E ── GND
                  GND
 B (X1-6) ──[10 kΩ]──┬── GPIO16
                   [10 kΩ]
                     GND        GND(ESP) ── X1-5
```

### Panel-Abtastung
```
 GPIO4…13 ──[1 kΩ]── Panel C1…C6     (Low = aktiv, sonst Eingang)
 GPIO1/2/42/41 ───── Panel D0…D3     (interner Pull-up)
 U5 Q0/Q1 ──[330 Ω]── Panel-LED grün/rot (Gegenpol nach Messung)
```

## Stückliste
| Teil | Anzahl |
|---|---|
| ESP32-S3-DevKitC-1 N16R8 | 1 |
| TFT SPI (ST7789 2,0" o. ä.) | 1 |
| 74HC595 + 100 nF | 4 |
| PC847 | 6 |
| PC817 | 2 |
| BC547 | 1 (+1 für SEL) |
| BAT43 (bzw. 1N4148) | 24 (falls nötig) |
| R 1 kΩ | 31 (24 Optos, 6 Panel, 1 Basis) |
| R 10 kΩ | 3 (/OE, Teiler B) |
| R 100 kΩ | 1 (+1) |
| R 330 Ω | 2 |
| R_L | 2 (Wert nach Messung) |
| 16-pol. Pfostenstecker, IDC-Kabel/-Buchsen | 2 / 2 |
| Kontakte für X1 im Druckteil | 6 |

## Offen (vor dem Aufbau)
1. X3 mit abgezogenem Panel messen: Treiber (getaktet) vs. Eingang (Pull-up), Low-Pegel ohne Panel.
2. Panel ohne Strom: welche Pins C1…C6, D0…D3, LEDs; Dioden; Kodierung (X3_matrix.md).
3. LED-Beschaltung: wo sitzt der Vorwiderstand, gemeinsame Anode/Kathode?
4. SEL 4/2: Pegel mit und ohne Schaltuhr; liest der 80C52 ihn?
5. X1-Kontaktmaße für den Einsatz; Versorgung aus 7 V AC (Belastbarkeit) oder USB.
