# ESP32-S3 als Bedienfeld-Ersatz – Schaltplan-Entwurf v4 (Stand 5.12.2026)

Vorgänger: backup/esp32_x3_schaltplan_v3.md (vor der X3-/X4-Messung), backup/esp32_x3_schaltplan_v2_parallel.md.
Grundlage: Panel-Scan mit Uno, X4-Durchgang, Oszi an X4 (alles in NOTES.md, X4_messtabelle.md).

## Was die Messungen festgelegt haben
- Die Trimatik scannt eine Diodenmatrix: Zeilen aktiv HIGH 5 V, je 1,04 ms, Folge X4-16 → 22 → 11 → 17,
  Burst bei 0 und +66 ms, alle 1,70 s. Spalten sind Eingänge mit Pull-down, aktiv ~4,5 V (5 V minus Diode).
- Ein Schalterkontakt = Strom von der Zeile über Kontakt und Diode (Anode Zeile) in die Spalte.
- 3 Panel-Zeilen auf X3 (X3-5 und X3-11 sind auf der Platine gebrückt), 1 Pumpen-Zeile nur auf X4-16.
- Alle 6 Drehschalter rein binär, 4 Bit je Schalter. Pumpenschalter: Kontakt zu = Abschalt (❄).
- LED-Steuerleitungen X3-7 (rot) / X3-8 (grün) sind statische 5-V-Logik, aktiv HIGH. X3-6 ≈ GND.
- X3-9 = LED-Versorgung ≈ 22,8 V. **Darf nie an den ESP.**

## Prinzip
- Das Original-Bedienfeld wird vom X3 der Platine 7458366 abgezogen und hängt nur noch am ESP (J2).
- Der ESP steckt per 16-pol. IDC-Kabel auf X3 (J1). 24 Optokoppler-Kontakte bilden die 6 Drehschalter statisch nach;
  jeder Kontakt sitzt wie im Original zwischen Zeile und Spalte, mit eigener Diode. Kein Timing nötig.
- Die LED-Leitungen der Trimatik liest der ESP über Spannungsteiler (gemeinsame Masse über X1-5).
- Optional: 2 weitere Kontakte von der Pumpen-Zeile X4-16 auf X3-14/13 bilden die Pumpenschalter nach
  (Draht vom Abzweig-Pfostenstecker am X4-Flachkabel; echte Schalter dann auf Automatik = offen).
- Die Schaltuhr wird gezogen; der ESP sitzt im 3D-gedruckten Einsatz an ihrer Stelle (X1) und beantwortet A/B.
- Board: ESP32-S3-DevKitC-1 N16R8. Display separat am SPI.

```
 USB-C 5V ─► ESP32-S3 ──SPI 11/12──┬──► TFT (CS 10, DC 9, BL 14)
                │                  └──► 4× 74HC595 (RCLK 8, /OE 18) ─► 6× PC847 (+1 PC827) ═► J1 = X3 Trimatik
                │                                                   └► U5 Q0/Q1: Panel-LEDs
                ├── Zeilen 4,5,6 ─► / Spalten 1,2,42,41 + 15,13,7,47 ◄── J2 = Original-Bedienfeld
                ├── 39, 40 ◄── Teiler 10k/20k ◄── X3-7 / X3-8 (LED-Logik Trimatik)
                └── 17 TX / 16 RX / 21 SEL ── BC547 / Teiler ── X1: A(3), B(6), SEL(2), GND(5)
```

## Steckerbelegung
| X3-Pin | Funktion | J1 (zur Trimatik) | J2 (zum Panel) |
|---|---|---|---|
| 1 / 2 / 3 / 4 | Spalte A Bit 0–3 | Kathoden der Kontakt-Dioden S1, S2, S3 | GPIO 1 / 2 / 42 / 41, Pull-down |
| 5 | Zeile 3a (S3), Trimatik: = X3-11 | Kollektoren OK5 (S3) | GPIO 6 (mit X3-11) |
| 6 | LED-Emitter (≈ GND) | n. c. | ESP-GND |
| 7 | LED rot, Steuerung | Teiler → GPIO 39 | U5 Q0 über 10 kΩ |
| 8 | LED grün, Steuerung | Teiler → GPIO 40 | U5 Q1 über 10 kΩ |
| 9 | LED-Versorgung | **n. c. (≈ 22,8 V!)** | +5 V (USB) |
| 10 | Zeile 2 (S2/S5) | Kollektoren OK3, OK4 | GPIO 5 |
| 11 | Zeile 3b (S6) | Kollektoren OK6 | GPIO 6 (mit X3-5) |
| 12 / 13 / 14 / 15 | Spalte B Bit 3 / 2 / 1 / 0 | Kathoden S4, S5, S6 (+ Pumpen auf 14/13) | GPIO 47 / 7 / 13 / 15, Pull-down |
| 16 | Zeile 1 (S1/S4) | Kollektoren OK1, OK2 | GPIO 4 |
J3 (optional, 1-pol.): X4-16 Pumpen-Zeile → Kollektoren OK7.

## GPIO-Belegung
| GPIO | Funktion | Bemerkung |
|---|---|---|
| 11 | SPI MOSI = 595 SER | geteilt mit Display |
| 12 | SPI SCLK = 595 SRCLK | geteilt mit Display |
| 10 | TFT CS | |
| 9 | TFT DC | TFT RST an EN oder RC |
| 14 | TFT Hintergrundlicht (PWM) | |
| 8 | 595 RCLK (Latch, alle) | |
| 18 | 595 /OE (alle) | 10 kΩ nach 3V3: beim Booten alle Kontakte offen |
| 17 | UART1 TX → A | invertiert, treibt BC547 |
| 16 | UART1 RX ← B | Teiler 10k/10k |
| 21 | SEL 4/2 | Funktion nach Messung |
| 4 / 5 / 6 | Panel-Zeile 1 / 2 / 3 (3 = X3-5 und X3-11 zusammen) | 1 kΩ in Reihe; aktiv HIGH, sonst LOW |
| 1, 2, 42, 41 | Panel Spalte A Bit 0–3 | interner Pull-down |
| 15, 13, 7, 47 | Panel Spalte B Bit 0–3 | interner Pull-down |
| 39 | LED rot aus Trimatik (X3-7) | Teiler 10k/20k, HIGH = an |
| 40 | LED grün aus Trimatik (X3-8) | Teiler 10k/20k, HIGH = an |
| 38 | frei | bei manchen Board-Versionen RGB-LED |
| 43, 44 | frei, wenn Konsole über die native USB-Buchse | |
Nicht benutzen: 0, 3, 45, 46 (Strapping), 19/20 (USB), 35–37 (PSRAM), 48 (RGB-LED).

## 595-Kette
Reihenfolge: ESP → U2 SER, U2 Q7' → U3 → U4 → U5. Je Schreibvorgang 4 Byte per SPI (Display-CS inaktiv),
erstes Byte landet in U5, dann RCLK-Puls. Vor jedem Latch immer alle 32 Bit neu schieben.
/MR fest an 3V3, VCC 3V3, je 100 nF.

| 595 | Q0–Q3 | Q4–Q7 | Byte |
|---|---|---|---|
| U2 | OK1 = S1 Normal (Zeile 1 × Spalte A) | OK2 = S4 Programm (Zeile 1 × B) | S1 + 16·S4 |
| U3 | OK3 = S2 reduziert (Zeile 2 × A) | OK4 = S5 Neigung (Zeile 2 × B) | S2 + 16·S5 |
| U4 | OK5 = S3 Trinkwasser (X3-5 × A) | OK6 = S6 Niveau (X3-11 × B) | S3 + 16·S6 |
| U5 | Q0 Panel-LED rot, Q1 Panel-LED grün, Q2 Pumpe HK A, Q3 Pumpe HK B (OK7, optional) | frei | |
Bitreihenfolge passt direkt: Qn = Bit n des Schaltercodes (Spalte B: Bit 0 = X3-15 … Bit 3 = X3-12).

Kodierung (Code 0–15, je Raste im Uhrzeigersinn +1):
S1 = Einstellung + 7 (−7…+8) · S2 = Einstellung + 9 (−9…+6) · S3: 0 → 0, sonst (T−30)/2 (32…60 °C) ·
S4: 0 Dauernd Abschalt, 1 Normal/Absenk, 2 Normal/reduziert, 3 Dauernd Normal, 4 Dauernd reduziert, 5 nur WW, 6–15 Diagnose 1–10 ·
S5: 0,2 0,4 0,6 0,7 0,8 0,9 1,0 1,1 1,2 1,4 1,6 1,8 2,0 2,2 2,4 2,6 · S6 = (Niveau + 12)/3 (−12…+33).

Sicherer Zustand: Beim Booten hält /OE alle Kontakte offen → Trimatik liest überall Code 0 = **Dauernd Abschalt mit
Frostschutz**, kein Warmwasser. Firmware übernimmt danach die Panel-Stellungen (Spiegeln) oder eigene Vorgaben.

## Teilschaltungen
### Koppelpunkt (24×, optional +2 für die Pumpen)
```
 595 Qx ──[680 Ω]──► LED (PC847-Kanal) ──► GND(ESP)          ≈ 3 mA
 Zeile (X3-16/10/5/11) ── C ┤PC847├ E ──►|── Spalte (X3-1…4 / 12…15)     1N4148, Anode an E
```
Wie der Originalschalter: Strom fließt nur, wenn die Zeile aktiv HIGH ist. Die Diode verhindert, dass eine aktive
Zeile über die Spalte rückwärts in eine inaktive Zeile speist, und lässt die Pumpenschalter-Bits auf X3-13/14 unberührt.
Spalte aktiv ≈ 5 V − 0,2 V (Sättigung) − 0,6 V ≈ 4,2 V (Original 4,5 V).

### LED-Erkennung (2×)
```
 X3-7 (rot) / X3-8 (grün) ──[10 kΩ]──┬── GPIO39 / GPIO40     4,8 V → 3,2 V, Last 0,16 mA
                                   [20 kΩ]
                                     GND(ESP)                 GND(ESP) = X1-5 = Trimatik-GND
```

### Schaltuhr-Stufe (unverändert)
```
 GPIO17 ──[1 kΩ]──┬── B  BC547   C ── A (X1-3)          TX invertiert: Ruhe = Transistor aus = A high
               [100k]            E ── GND
                  GND
 B (X1-6) ──[10 kΩ]──┬── GPIO16
                   [10 kΩ]
                     GND        GND(ESP) ── X1-5
```

### Panel-Abtastung und Panel-LEDs
```
 GPIO4/5/6 ──[1 kΩ]── Panel-Zeile (X3-16 / X3-10 / X3-5+X3-11)     eine HIGH, die anderen LOW
 GPIO 1,2,42,41 / 15,13,7,47 ── Panel-Spalten                        interner Pull-down, HIGH = Kontakt zu
 U5 Q0/Q1 ──[10 kΩ]── Panel X3-7/X3-8 (Basis Treibertransistor)
 +5 V ── Panel X3-9 (LED-Versorgung)    ESP-GND ── Panel X3-6
```
Spalte liest ≈ 3,3 V − Diode ≈ 2,8 V > 2,48 V (V_IH). Panel-Dioden verhindern Übersprechen.
Panel-LEDs leuchten mit 5 V statt 22,8 V schwächer (Vorwiderstand im Panel) – Helligkeit testen.

## Stückliste
| Teil | Anzahl |
|---|---|
| ESP32-S3-DevKitC-1 N16R8 | 1 |
| TFT SPI (ST7789 2,0" o. ä.) | 1 |
| 74HC595 + 100 nF | 4 |
| PC847 | 6 |
| PC827 (Pumpenschalter, optional) | 1 |
| 1N4148 | 24 (+2) |
| BC547 | 1 (+1 für SEL) |
| R 680 Ω | 24 (+2) |
| R 1 kΩ | 4 (3 Panel-Zeilen, 1 Basis) |
| R 10 kΩ | 7 (/OE, Teiler B ×2, Panel-LED-Basis ×2, LED-Teiler ×2) |
| R 20 kΩ | 2 |
| R 100 kΩ | 1 (+1) |
| 16-pol. Pfostenstecker, IDC-Kabel/-Buchsen | 2 / 2 |
| 1-pol. Buchse für X4-16 (optional) | 1 |
| Kontakte für X1 im Druckteil | 6 |
Entfallen gegenüber v3: 2× PC817, 2× R_L, 2× 330 Ω, BAT43.

## Offen
1. Pull-down der Spalten (Wert): bestimmt den nötigen Opto-Strom. Erst ein Kanal als Muster aufbauen und messen.
2. Helligkeit der Panel-LEDs an 5 V.
3. SEL 4/2: Pegel mit und ohne Schaltuhr; liest der 80C52 ihn?
4. X1-Kontaktmaße für den Einsatz; Versorgung aus 7 V AC (Belastbarkeit) oder USB.
5. Buspegel A/B nachmessen (Oszi-Offset +1,7 V in 5/10 V/div); gelegentlicher 4,5-ms-Puls auf Spalte A0.
