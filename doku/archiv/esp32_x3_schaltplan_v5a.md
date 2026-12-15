# ESP32-S3 zwischen CPU-Board und X4 – Schaltplan-Entwurf v5 (Stand 5.12.2026)

Vorgänger: backup/esp32_x3_schaltplan_v4.md (ESP im Panelkabel X3), v3, v2.
Grundlage: Panel-Scan (Uno), X4-Durchgang, Oszi an X4, A/B-Dekodierung (NOTES.md, X4_messtabelle.md).

## Prinzip
- Das 26-pol. X4-Flachkabel vom CPU-Board (80C52) steckt auf dem ESP-Board (J1 „CPU“). Ein kurzes zweites
  26-pol. Kabel geht vom ESP-Board (J2 „Platine“) auf X4 der Platine 7458366. Panel, Schaltuhr und
  Pumpenschalter bleiben unverändert an ihrem Platz.
- **Aufgetrennt** (J1 ≠ J2): die 8 Spalten und die Busleitungen A und B. Alles andere ist 1:1 durchverbunden.
- **Bypass:** 5 Signalrelais (je 2× Umschalter) verbinden die 10 aufgetrennten Leitungen im Ruhezustand direkt
  (Ruhekontakte). Ohne ESP oder bei Fehler arbeitet die Anlage wie original. Zieht der ESP die Relais an, übernimmt er.
- **Schalter:** Der ESP liest die Panel-Spalten auf der Platinenseite synchron zu den durchgeschleiften Zeilen
  (kennt also jederzeit die echten Knopf- und Pumpenschalter-Stellungen, auch im Bypass) und gibt zur CPU über
  26 Optokoppler-Kontakte (Zeile → PC847 → 1N4148 → Spalte) aus, was gelten soll.
- **Bus:** Zur CPU spielt der ESP die Schaltuhr: Er beantwortet 0F 7F, 0F 45 (Kanäle HK A 0x11, HK B 0x22, WW 0x44,
  Zirk. 0x88) und nach Codieränderung 0F 64..67. Zur echten Schaltuhr spielt er die CPU: Er reicht jedes Telegramm von B
  weiter, auch die 1F-Messwerte und 1F 64..67, damit Display und Codierung der Uhr stimmen. UART1 = CPU-Seite,
  UART2 = Schaltuhr-Seite, je 1200 Bd 8E1. Protokoll vollständig in BUSPROTOKOLL.md.
- **Vorrang:** Dreht jemand am Panel oder verstellt die Schaltuhr, sieht der ESP das (Panel-Spalten bzw. geänderte
  Schaltuhr-Antworten) und übernimmt die Änderung – das Original überstimmt die ESP-Vorgabe.
- **Umschalten ohne Ruck:** Erst 595 auf die gelesenen Panel-Werte setzen, /OE frei, dann in einer Buspause die
  Relais anziehen. Beide Wege liefern in dem Moment dasselbe.

```
 CPU-Board ══ J1 ══╦════ durchgeschleift: Zeilen 11/16/17/22, LED 18–21, 7 V AC 7/8, GND 5, frei 1–4/6 ════╦══ J2 ══ Platine 7458366
                   ║                                                                                    ║        (Panel X3, Schaltuhr X1,
                   ╠═ Spalten 12–15/23–26, A 10, B 9 ══[ 5× Relais, Ruhe = Bypass ]═════════════════════╣         Pumpenschalter X2)
                   ║          ▲ CPU-Seite                                           Platinenseite ▼      ║
                   ║   7× PC847 + 1N4148 (26 Kontakte)              Teiler 10k/20k: Spalten + Zeilen lesen
                   ║          ▲ 4× 74HC595 (SPI)                    Bus-Brücke: UART1 ↔ CPU, UART2 ↔ Schaltuhr
                   ╚═══════════════════════ ESP32-S3 (USB 5 V), TFT am SPI ═══════════════════════════════╝
```

## Steckerbelegung J1 (CPU) / J2 (Platine), Pin = X4-Pin
| X4 | Signal | J1 ↔ J2 | ESP |
|---|---|---|---|
| 1–4, 6 | unbelegt | durch | – |
| 5 | GND | durch | ESP-GND |
| 7, 8 | 7 V AC (Schaltuhr) | durch | – |
| 9 | B (CPU → Schaltuhr) | **Relais K5b** | J1: RX UART1 · J2: TX UART2 (BC547) |
| 10 | A (Schaltuhr → CPU) | **Relais K5a** | J1: TX UART1 (BC547) · J2: RX UART2 |
| 11 | Zeile S1/S4 | durch | lesen (Teiler) + Kollektoren S1, S4 |
| 12 / 13 / 14 / 15 | Spalte B Bit 0 / 1 / 2 / 3 | **Relais K3, K4** | J2: lesen · J1: Kontakte S4, S5, S6, Pumpen (13, 14) |
| 16 | Zeile Pumpenschalter | durch | lesen + Kollektoren Pumpen |
| 17 | Zeile S2/S5 | durch | lesen + Kollektoren S2, S5 |
| 18 | LED-Versorgung ≈ 22,8 V | durch | **nicht anschließen** |
| 19 / 20 | LED grün / rot (5-V-Logik) | durch | optional lesen (GPIO 43/44) |
| 21 | LED-Emitter ≈ GND | durch | – |
| 22 | Zeile S3/S6 | durch | lesen + Kollektoren S3, S6 |
| 23 / 24 / 25 / 26 | Spalte A Bit 3 / 2 / 1 / 0 | **Relais K1, K2** | J2: lesen · J1: Kontakte S1, S2, S3 |
Relaiszuordnung: K1 = 26 + 25, K2 = 24 + 23, K3 = 12 + 13, K4 = 14 + 15, K5 = 10 + 9. Je Leitung der Ruhekontakt
(NC) zwischen J1 und J2; Arbeitskontakte unbenutzt.

## GPIO-Belegung
| GPIO | Funktion | Bemerkung |
|---|---|---|
| 11 / 12 | SPI MOSI / SCLK | 595 und Display |
| 10 / 9 / 14 | TFT CS / DC / Hintergrundlicht | TFT-RST an EN |
| 8 / 18 | 595 RCLK / /OE | /OE 10 kΩ nach 3V3: beim Booten alle Kontakte offen |
| 17 | UART1 TX → A zur CPU (J1-10) | invertiert, BC547 open collector |
| 16 | UART1 RX ← B von der CPU (J1-9) | Teiler 10k/20k |
| 21 | UART2 TX → B zur Schaltuhr (J2-9) | invertiert, BC547 open collector, Pull-up 4,7 kΩ nach 5 V an J2-9 |
| 47 | UART2 RX ← A von der Schaltuhr (J2-10) | Teiler 10k/20k, Pull-up 4,7 kΩ nach 5 V an J2-10 |
| 4 / 5 / 6 / 7 | Zeile X4-16 / 22 / 11 / 17 lesen | Teiler 10k/20k, HIGH = Zeile aktiv |
| 1 / 2 / 42 / 41 | Spalte A Bit 0–3 (J2-26/25/24/23) lesen | Teiler 10k/20k (= Pull-down für die Platinenseite) |
| 15 / 13 / 40 / 39 | Spalte B Bit 0–3 (J2-12/13/14/15) lesen | dito |
| 38 | Relais (über ULN2003A) | HIGH = ESP übernimmt; bei Boards mit RGB-LED an 38 stattdessen 43 |
| 43 / 44 | optional: LED grün / rot (X4-19/20) | nur wenn Konsole über native USB-Buchse |
Nicht benutzen: 0, 3, 45, 46 (Strapping), 19/20 (USB), 35–37 (PSRAM), 48 (RGB-LED).

## 595-Kette (U2 → U3 → U4 → U5, 4 Byte per SPI, dann RCLK)
| 595 | Q0–Q3 | Q4–Q7 | Byte |
|---|---|---|---|
| U2 | OK1 = S1 Normal (Zeile 11 × Spalte A) | OK2 = S4 Programm (Zeile 11 × B) | S1 + 16·S4 |
| U3 | OK3 = S2 reduziert (Zeile 17 × A) | OK4 = S5 Neigung (Zeile 17 × B) | S2 + 16·S5 |
| U4 | OK5 = S3 Trinkwasser (Zeile 22 × A) | OK6 = S6 Niveau (Zeile 22 × B) | S3 + 16·S6 |
| U5 | Q1 Pumpe HK A, Q2 Pumpe HK B (OK7, Zeile 16 × B1/B2) | frei | 2·A + 4·B |
Qn = Bit n des Codes; Spalte A Bit 0 = X4-26 … Bit 3 = X4-23, Spalte B Bit 0 = X4-12 … Bit 3 = X4-15.
Pumpen: Bit = 1 heißt Abschalt (Kontakt zu).

Kodierung: S1 = Einst. + 7 · S2 = Einst. + 9 · S3: 0 = aus, sonst (T−30)/2 · S4: 0 Dauernd Abschalt, 1 Normal/Absenk,
2 Normal/reduziert, 3 Dauernd Normal, 4 Dauernd reduziert, 5 nur WW, 6–15 Diagnose 1–10 ·
S5: 0,2 0,4 0,6 0,7 0,8 0,9 1,0 1,1 1,2 1,4 1,6 1,8 2,0 2,2 2,4 2,6 · S6 = (Niveau + 12)/3.

## Teilschaltungen
### Koppelpunkt (26×)
```
 595 Qx ──[680 Ω]──► LED (PC847-Kanal) ──► GND           ≈ 3 mA
 Zeile (X4-11/17/22/16) ── C ┤PC847├ E ──►|── Spalte J1 (CPU-Seite)      1N4148, Anode an E
```
Wirkt wie Schalter + Diode im Panel. Im Bypass (Relais stromlos) hält /OE alle Kontakte offen.

### Bypass (5×)
```
 J1-Leitung ──── NC ┤K├ COM ──── J2-Leitung        Relais stromlos: durchverbunden (Original)
 +5 V ── Spule K1…K5 (parallel) ── ULN2003A-Ausgang ◄── GPIO38   (ULN mit Freilaufdioden)
```
Signalrelais 5 V, 2× UM, z. B. HFD2/005, Omron G5V-2 5 VDC, Panasonic TQ2-5V (je ≈ 30–40 mA).

### Mitlesen Zeilen und Panel-Spalten (12×)
```
 X4-Leitung ──[10 kΩ]──┬── GPIO          5 V → 3,3 V; 4,5 V → 3,0 V
                    [20 kΩ]
                      GND               zugleich Pull-down der Panel-Spalten (30 kΩ), solange das Relais offen ist
```

### Bus-Brücke (je Seite 1× Senden, 1× Empfangen)
Gemessen 5.12.: 5-V-Bus (Ruhe 5,1 V, Low 0 V). B = X4-9 sendet die CPU, A = X4-10 antwortet die Schaltuhr
nach ≈ 0,2–0,3 ms. Ohne Schaltuhr bleiben A und B auf 5 V -> Pull-ups sitzen auf dem CPU-Board.
```
 GPIO17 (TX1, invertiert) ──[1 kΩ]──┬── B BC547  C ── J1-10 (A zur CPU)        Pull-up vom CPU-Board
                                 [100 kΩ]        E ── GND
 J1-9 (B von der CPU) ──[10 kΩ]──┬── GPIO16 (RX1)
                              [20 kΩ]  GND
 +5 V ──[4,7 kΩ]──┬── J2-9 (B zur Schaltuhr) ── C BC547 ◄─[1 kΩ]─ GPIO21 (TX2, invertiert, 100 kΩ nach GND)
 +5 V ──[4,7 kΩ]──┬── J2-10 (A von der Schaltuhr) ──[10 kΩ]──┬── GPIO47 (RX2)
                                                          [20 kΩ]  GND
```
Die Firmware muss Abfragen der CPU sofort (im Empfangs-Interrupt) beantworten.

## Stückliste
| Teil | Anzahl |
|---|---|
| ESP32-S3-DevKitC-1 N16R8 | 1 |
| TFT SPI (ST7789 2,0" o. ä.) | 1 |
| 74HC595 + 100 nF | 4 |
| PC847 | 7 |
| 1N4148 | 26 |
| Signalrelais 5 V, 2× UM | 5 |
| ULN2003A | 1 |
| BC547 | 2 |
| R 680 Ω | 26 |
| R 1 kΩ | 2 |
| R 10 kΩ | 15 (12 Teiler, 2 RX-Teiler, /OE) |
| R 20 kΩ | 14 |
| R 100 kΩ | 2 |
| R 4,7 kΩ (Pull-ups Schaltuhr-Seite) | 2 |
| 26-pol. Wannenstecker | 2 |
| 26-pol. IDC-Kabel kurz (J2 → X4 Platine) | 1 |
Entfallen gegenüber v4: X3-Stecker, Panel-Ansteuerung, Schaltuhr-Einsatz/X1-Kontakte, LED-Teiler (optional).

## Firmware-Eckpunkte (aus BUSPROTOKOLL.md)
- Abfragen der CPU sofort im RX-Interrupt beantworten (Uhr antwortet nach 0,2–0,3 ms); bekannte Abfragen: 0F 7F, 0F 45, 0F 64..67.
- Relais erst anziehen, wenn die Firmware antwortet; Watchdog lässt sie abfallen. Sonst Störungsblinken nach wenigen Sekunden.
- Vorrang: geänderte Kanalantwort der Uhr bzw. geänderte Panel-Spalten übernehmen.
- Codierung lesen aus 1F 64..67 beim Start; setzen über 0F 7F -> 84, danach Rücklesen 0F 67..64 (je 2×, ≈ 20 s) beantworten.
- Warmwasser sofort stoppen: Kanal 0x44 aus genügt nicht für eine laufende Ladung -> zusätzlich S3-Code 0 ausgeben.
- Codierung 23 beachten (S3-Skala 32–60 bzw. 52–80 °C).

## Messaufgaben
1. ~~A/B: Pegel, Richtung, Pull-ups~~ – erledigt: 5-V-Bus, B = CPU (X4-9), A = Schaltuhr (X4-10), Pull-ups auf dem CPU-Board.
2. ~~Verhalten ohne Antwort~~ – erledigt: Störungsblinken nach wenigen Sekunden, kein Buscode.
3. ~~0F 45 Gegenprobe~~ – erledigt: Bits je Kanal, Wirkung von HK A und WW nachgewiesen.
4. ~~Busmitschnitt mit Bedienung der Uhr~~ – erledigt (Uno-Mitleser): Abfragen, Programmieren, Codierebene, Diagnose 1–10.
5. **Offen, mit dem ersten Muster-Kanal (an der Dummy-Regelung):** PC847 + 1N4148 an der laufenden Anlage, Spalte muss sauber ≈ 4,2 V erreichen.
6. **Offen, mit dem Prototyp (an der Dummy-Regelung):** tolerierte Antwortverzögerung der CPU; Bitlage 20A/20B in 1F 25.
7. Nebenbei: gelegentlicher 4,5-ms-Puls auf Spalte A0 vor dem Scan – Herkunft.
