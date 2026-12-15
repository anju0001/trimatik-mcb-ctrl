# ESP32 an X3 – Mitlesen + Schalter-Emulation (Entwurf, Stand 4.12.2026 nach X3-Messung)

Ziel: ESP32 liest die X3-Leitungen mit (Knopfstellungen) und kann alle 6 Drehschalter (je 4 Bit) parallel
zu den Original-Kontakten nachbilden. Zusätzlich A/B mitlesen.

**Messbefund X3 (ändert den ersten Entwurf):** Pegel high ≈ 6,3 V, low ≈ 1,5 V; Abtastung sehr langsam
(Phasen 100–440 ms). Deshalb:
- **Optokoppler (PC847) statt 74HCT4066** (4066 an 5 V verträgt keine 6,3 V; Optokoppler sind galvanisch
  getrennt und brauchen keine Trimatik-Versorgung -> Netz +5V_T entfällt). PhotoMOS (AQW212) ginge auch, ist aber deutlich teurer.
- **Spannungsteiler** an den ESP-Eingängen, weil 1,5 V Low für den ESP32 kein sicheres Low ist.

> **Vor Stufe 2 noch zu klären:**
> 1. Welche X3-Pins sind die 6 Schalter-Leitungen **C1…C6**, welche die 4 Bit-Leitungen **D0…D3**? (Stufe 1)
> 2. Hat die Original-Matrix Dioden, und wie herum? -> D101…D124 (sonst Drahtbrücke).
> 3. 2 der 16 X3-Pins gehen zu den LEDs -> nicht schalten, nicht zwingend mitlesen.

## Übersicht
```
 USB-Netzteil 5V ──► ESP32-DevKit (WROOM-32) ──3V3──► 3× 74HC595 ──► 24× LED der Optokoppler (6× PC847)
                         │                                              │ (galvanisch getrennt)
                         │                                      Transistorseite: Cn ↔ Dj parallel zu Knopf
   X4-Abzweig ◄──────────┼── 14× Teiler 100k/100k ◄── X3-Leitungen (ohne LED-Pins)   Stufe 1
   (26-pol.)             ├──  2× Teiler 10k/10k   ◄── A, B                           Stufe 1
                         └── GND ── eine Leitung ── GND (X1 Kontakt 5 / GND-Pin an X4)
```
Die Optokoppler-Transistorseite braucht keine Masseverbindung; GND nur für die Mitlese-Teiler.

## Stufe 1 – Mitlesen

### X3 -> ESP32 (je Teiler 100 kΩ / 100 kΩ)
```
 X3-Pin ──[Ra 100k]──┬── GPIO        6,3 V -> 3,15 V (High sicher, VIH ≥ 2,5 V)
                     [Rb 100k]       1,5 V -> 0,75 V (Low sicher, VIL ≤ 0,8 V)
                     │               Belastung der Matrix: ≤ 32 µA
                    GND
```
Falls andere X3-Pins andere Pegel zeigen: Teiler anpassen (Ziel: High ≥ 2,6 V, Low ≤ 0,7 V).

| X3-Pin | ESP32-GPIO | | X3-Pin | ESP32-GPIO |
|---|---|---|---|---|
| a | 34 (nur Eingang) | | h | 14 |
| b | 35 (nur Eingang) | | i | 13 |
| c | 36 VP (nur Eingang) | | j | 4 |
| d | 39 VN (nur Eingang) | | k | 16 |
| e | 32 | | l | 17 |
| f | 33 | | m | 18 |
| g | 25 | | n | 19 |
a…n = die 14 X3-Pins ohne die 2 LED-Pins (Zuordnung X3 ↔ X4-Pin aus X4_messtabelle.md).

### A/B -> ESP32 (Teiler 10k/10k, 6,5 V -> 3,25 V)
```
 A ──[10k]──┬── GPIO21          B ──[10k]──┬── GPIO22
           [10k]                          [10k]
            │                              │
           GND                            GND
```
1200 Bd 8E1 (UART2 RX = GPIO21 für A, UART1 RX = GPIO22 für B).

## Stufe 2 – Schalter-Emulation mit Optokopplern

### Ansteuerung: 3× 74HC595 (U1…U3) an 3,3 V vom ESP32
| Signal | ESP32-GPIO | 595-Pin | Bemerkung |
|---|---|---|---|
| SER | 15 | U1 Pin 14 | U1 Q7' (9) -> U2 SER, U2 Q7' -> U3 SER |
| SRCLK | 2 | 11 (alle) | |
| RCLK | 23 | 12 (alle) | |
| /OE | 5 | 13 (alle) | **10 kΩ Pull-up nach 3V3** -> beim Booten/Reset Ausgänge hochohmig = alle Kontakte offen |
| /MR | – | 10 (alle) | fest 3V3 |
| VCC/GND | – | 16 / 8 | 3V3 vom ESP32, je 100 nF |

595-Pinout: Q0 = 15, Q1…Q7 = 1…7, Q7' = 9.

### Optokoppler: 6× PC847 (4 Kanäle je Gehäuse, DIP-16) – ein PC847 je Drehschalter
Alternativ 24× PC817 (Einzel-Optokoppler).
```
 PC847:  LED-Seite   Pin 1 A1, 2 K1, 3 A2, 4 K2, 5 A3, 6 K3, 7 A4, 8 K4
         Transistor  Pin 16 C1, 15 E1, 14 C2, 13 E2, 12 C3, 11 E3, 10 C4, 9 E4

 Ansteuerung:   595 Qx ──[R 1kΩ]──► A ─ LED ─ K ── GND        (≈ 2 mA; 8 × 2 mA = 16 mA je 595)

 Kontakt (Richtung: Strom fließt von der hochgezogenen Leitung zur aktiv nach unten gezogenen):
   Dj (X3, Pull-up ≈ 6,3 V) ──── C ─┤PC847├─ E ────►|──── Cn (X3, aktiv ≈ 1,5 V)
                                                   1N4148 (Anode an E)
```
- **Richtung prüfen (Stufe 1):** Welche Leitung wird aktiv nach unten gezogen (Schalter-Leitung Cn oder
  Bit-Leitung Dj)? An die hochgezogene Leitung kommt der Kollektor, an die nach unten gezogene die Diode (Kathode).
- Die 1N4148 schützt den Transistor vor Rückwärtsspannung (U_EC max ≈ 6 V) und ersetzt ggf. die Matrix-Diode.
- Sättigung ≈ 0,2 V + Diode 0,7 V ≈ 0,9 V: liegt unter dem gemessenen Low (1,5 V) -> wird sicher als
  „geschlossen“ erkannt. Falls nicht: Diode durch Schottky (BAT43/BAT85, ≈ 0,3 V) ersetzen.

### Zuordnung
| Drehschalter | 595-Ausgänge | Optokoppler | Kanal 1…4 |
|---|---|---|---|
| S1 | U1 Q0–Q3 | K1 (PC847) | C1 ↔ D0, D1, D2, D3 |
| S2 | U1 Q4–Q7 | K2 | C2 ↔ D0…D3 |
| S3 | U2 Q0–Q3 | K3 | C3 ↔ D0…D3 |
| S4 | U2 Q4–Q7 | K4 | C4 ↔ D0…D3 |
| S5 | U3 Q0–Q3 | K5 | C5 ↔ D0…D3 |
| S6 | U3 Q4–Q7 | K6 | C6 ↔ D0…D3 |

**Warum das sicher ist:**
- Kontakt parallel zum Original-Knopf: beide verbinden dieselben Punkte, kein Kurzschluss möglich.
- Galvanisch getrennt: Steuerseite (ESP, 3,3 V) hat keine elektrische Verbindung zur Matrix.
- ESP aus/Reset: /OE high -> keine LED bestromt -> alle Kontakte offen -> Knöpfe gelten.

## Bedienregel
- Drehschalter, die der ESP steuern soll, auf die Stellung „alle Kontakte offen“ drehen (aus Stufe 1).
- Software: Mitlesen zeigt Knopfcode ≠ eigener Code -> alle Kanäle dieses Schalters AUS (Hand hat Vorrang).

## Stückliste
| Teil | Anzahl | Stufe |
|---|---|---|
| ESP32-DevKit (WROOM-32, 38-pin) | 1 | 1 |
| Widerstand 100 kΩ | 28 | 1 |
| Widerstand 10 kΩ | 4 (+1 für /OE) | 1 (+2) |
| 26-pol. IDC-Abzweig (vorhanden) | 1 | 1 |
| USB-Netzteil 5 V ≥ 1 A | 1 | 1 |
| 74HC595 | 3 | 2 |
| PC847 (oder 24× PC817) | 6 | 2 |
| Widerstand 1 kΩ | 24 | 2 |
| 1N4148 (Schutz + Matrixdiode) | 24 | 2 |
| Kondensator 100 nF | 3 | 2 |
| Lochraster, IC-Sockel | | 2 |

## GPIO-Übersicht ESP32
| GPIO | Funktion |
|---|---|
| 34, 35, 36, 39, 32, 33, 25, 14, 13, 4, 16, 17, 18, 19 | X3 mitlesen (14) |
| 21 / 22 | A / B mitlesen |
| 15, 2, 23, 5 | 595 SER, SRCLK, RCLK, /OE |
| 26, 27 | frei -> z. B. 26 = A senden (Schaltuhr-Emulation, über NPN oder PC817 als Open Collector) |
| 0, 12 | Strapping, frei lassen |
