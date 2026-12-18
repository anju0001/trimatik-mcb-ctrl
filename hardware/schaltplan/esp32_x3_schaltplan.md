# ESP32-S3 zwischen CPU-Board und X4 – Schaltplan v5.3 (Stand 9.12.2026: Platine v2.3)

**v5.3 gegenüber v5.2 (7.12.2026):** 1-Wire für **2 × DS18B20** (Vorlauf/Rücklauf) an **IO20**:
J4/J5 (Phoenix MCV 1,5/3-G-3,5 stehend + Push-in-Stecker FMC 1,5/3-ST-3,5, 3-polig) parallel an der Vorderkante,
Belegung 1 = 3V3, 2 = DQ, 3 = GND; R46 4,7 kΩ DQ → 3V3, R47 100 Ω DQ → IO20. Fühler dreiadrig (nicht parasitär).
IO19/20 (nativer USB) werden nicht gebraucht: erstes Flashen über den UART-USB-Anschluss des DevKit, danach OTA.

**v5.2 gegenüber v5.1 (Review 6.12.2026 eingearbeitet):**
- ESP-Treiber (26 Optokoppler-Dioden, Bus-Sender Q2/Q3) hängen an den **Arbeitskontakten (NO)** der Relais: im Bypass
  ist nichts vom ESP mehr an den Originalleitungen, auch nicht bei hängender Firmware.
- **Hardware-Watchdog** U6 (74HC123): Relais und 595-Ausgänge (/OE) nur aktiv, solange die Firmware RCLK-Flanken
  liefert (Abfall nach ≈ 0,47 s); ein Hardware-Reset (EN low) löscht sofort; Software-Resets (Panic, Task-WDT, Brownout, esp_restart) ziehen EN nicht – dann sperrt Q1 sofort (IO38 hochohmig, R2), U6 läuft bis ≈ 0,47 s aus. Spulenstrom über Q1 (PWM) und Q4 (Watchdog) in Reihe.
- **Bypass-Jumper JP1** in der Spulenversorgung: gezogen = Relais können nicht anziehen = Original.
- Alle Teiler **100k/200k** statt 10k/20k (stromloser ESP belastete den Bus auf ≈ 2,7 V, Messung 6.12.);
  damit auch der High-Pegel an IO47 unkritisch (≈ 3,1–3,3 V).
- Touch-SCL von IO44 (U0RXD, von der USB-UART-Brücke getrieben) auf **IO0**; RCLK auf **IO45** (100k nach GND);
  frei gewordene IO8/IO18 lesen die **LED-Leitungen X4-19/20** (Störungsblinken).
- SCK/MOSI zum Display über **47 Ω**. Pull-up R7 der Sender-Seite B ohne Schottky (nur über NO an der Leitung).

Vorgänger: doku/archiv/esp32_x3_schaltplan_v4.md (ESP im Panelkabel X3), v3, v2.
Grundlage: Panel-Scan (Uno), X4-Durchgang, Oszi an X4, A/B-Dekodierung (NOTES.md, messungen/X4_messtabelle.md).

## Prinzip
- Zwei neue 26-pol. Flachkabel: CPU-Board (80C52) -> ESP-Board J1 „CPU“ und ESP-Board J2
  „Platine“ -> X4 der Platine 7458366. Das Original-Flachkabel bleibt unverändert für den Rückbau. Panel, Schaltuhr und
  Pumpenschalter bleiben unverändert an ihrem Platz.
- **Aufgetrennt** (J1 ≠ J2): die 8 Spalten und die Busleitungen A und B. Alles andere ist 1:1 durchverbunden.
- **Bypass:** 5 Signalrelais (je 2× Umschalter) verbinden die 10 aufgetrennten Leitungen im Ruhezustand direkt
  (Ruhekontakte). Ohne ESP oder bei Fehler arbeitet die Anlage wie original. Zieht der ESP die Relais an, übernimmt er:
  dann schaltet jeder Umschalter die CPU-Leitung vom Ruhekontakt (Platine) auf den Arbeitskontakt (ESP-Treiber) um.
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
                   ║   7× PC847 + 1N4148 (26 Kontakte)              Teiler 100k/200k: Spalten/Zeilen/LEDs
                   ║          ▲ 4× 74HC595 (SPI)                    Bus-Brücke: UART1 ↔ CPU, UART2 ↔ Schaltuhr
                   ╚═══════════════════════ ESP32-S3 (USB 5 V), E-Paper+Touch ═══════════════════════════╝
```

## Steckerbelegung J1 (CPU) / J2 (Platine), Pin = X4-Pin
| X4 | Signal | J1 ↔ J2 | ESP |
|---|---|---|---|
| 1–4, 6 | unbelegt | durch | – |
| 5 | GND | durch | ESP-GND |
| 7, 8 | 7 V AC (Schaltuhr) | durch | – |
| 9 | B (CPU → Schaltuhr) | **Relais K5b** | J1: RX UART1 (immer) · K5b NO: TX UART2 (BC547) zur Schaltuhr |
| 10 | A (Schaltuhr → CPU) | **Relais K5a** | K5a NO: TX UART1 (BC547) zur CPU · J2: RX UART2 (immer) |
| 11 | Zeile S1/S4 | durch | lesen (Teiler) + Kollektoren S1, S4 |
| 12 / 13 / 14 / 15 | Spalte B Bit 0 / 1 / 2 / 3 | **Relais K3, K4** | J2: lesen · NO → J1: Kontakte S4, S5, S6, Pumpen (13, 14) |
| 16 | Zeile Pumpenschalter | durch | lesen + Kollektoren Pumpen |
| 17 | Zeile S2/S5 | durch | lesen + Kollektoren S2, S5 |
| 18 | LED-Versorgung ≈ 22,8 V | durch | **nicht anschließen** |
| 19 / 20 | LED grün / rot (5-V-Logik, an ≈ 4,8 V) | durch | lesen: IO8 / IO18 (Teiler 100k/200k) |
| 21 | LED-Emitter ≈ GND | durch | – |
| 22 | Zeile S3/S6 | durch | lesen + Kollektoren S3, S6 |
| 23 / 24 / 25 / 26 | Spalte A Bit 3 / 2 / 1 / 0 | **Relais K1, K2** | J2: lesen · NO → J1: Kontakte S1, S2, S3 |
Relaiszuordnung: K1 = 26 + 25, K2 = 24 + 23, K3 = 12 + 13, K4 = 14 + 15, K5 = 10 + 9. Je Leitung: COM an J1 (CPU),
NC an J2 (Platine), NO an den ESP-Treiber. Ausnahme B (X4-9): COM an J2 (Schaltuhr), NC an J1, NO am Sender Q3.

## GPIO-Belegung
| GPIO | Funktion | Bemerkung |
|---|---|---|
| 11 / 12 | SPI MOSI / SCLK | 595 und Display |
| 10 / 9 / 14 | E-Paper CS / D/C / BUSY (Eingang) | Adapter-Pi-Leiste P1-24 / 22 / 18; MOSI P1-19, SCK P1-23 |
| 43 / 0 | Touch I2C SDA / SCL (FT6336U, 0x38) | P1-33 / 31, 10k-Pull-ups auf dem Adapter (halten IO0 beim Booten HIGH); keine serielle Konsole (native USB = IO20 1-Wire, U0TXD = SDA): UART0-Logs abschalten, Logging über WLAN. IO44 bleibt frei (U0RXD wird von der USB-UART-Brücke des DevKit getrieben) |
| EN | E-Paper-RES (P1-11) und Touch-RST (P1-37), eine Ader (J3-9) | Firmware: Power-off (0x02) statt Deep Sleep, RST nur beim Booten; Touch-INT (P1-35) über J3-14 an GPIO3 |
| J3 Erweiterung (2×7), Display und I2C-Teile, siehe `../x4_pcb/ERWEITERUNG_J3.md` | 1 3V3 · 2 GND · 3 SCK (47 Ω) · 4 GND · 5 MOSI (47 Ω) · 6 CS · 7 D/C · 8 BUSY · 9 RST (EN) · 10 GND · 11 SDA (IO43) · 12 SCL (IO0) · 13 GND · 14 Touch-INT (GPIO3) | Ader n = Pin n; Gegenseite Pi-Pins 1, 6, 23, 9, 19, 24, 22, 18, 11+37, 14, 33, 31, 20, 35 |
| 45 | 595 RCLK + Watchdog-Trigger (U6 1B) | 100 kΩ nach GND (Strapping LOW = VDD_SPI 3,3 V); Firmware latcht mindestens alle 100 ms |
| – | 595 /OE | von U6 1/Q: Ausgänge nur bei laufendem Watchdog aktiv |
| 8 / 18 | LED grün X4-19 / rot X4-20 lesen | Teiler 100k/200k |
| 17 | UART1 TX → A zur CPU (J1-10) | invertiert, BC547 open collector |
| 16 | UART1 RX ← B von der CPU (J1-9) | Teiler 100k/200k |
| 21 | UART2 TX → B zur Schaltuhr (K5b NO → J2-9) | invertiert, BC547 open collector, Pull-up 4,7 kΩ nach 5 V am NO-Kontakt |
| 47 | UART2 RX ← A von der Schaltuhr (J2-10) | Teiler 100k/200k, Pull-up 4,7 kΩ (über Schottky) nach 5 V an J2-10 |
| 4 / 5 / 6 / 7 | Zeile X4-16 / 22 / 11 / 17 lesen | Teiler 100k/200k, HIGH = Zeile aktiv |
| 1 / 2 / 42 / 41 | Spalte A Bit 0–3 (J2-26/25/24/23) lesen | Teiler 100k/200k (= Pull-down für die Platinenseite) |
| 15 / 13 / 40 / 39 | Spalte B Bit 0–3 (J2-12/13/14/15) lesen | dito |
| 38 | Relais (PWM über N-FET Q1, in Reihe mit Watchdog-FET Q4) | HIGH = ESP übernimmt; fest verdrahtet (RGB-LED des Klons sitzt an 48, geprüft 6.12.2026) |
| 20 | 1-Wire DQ (2 × DS18B20 an J4/J5) | über 100 Ω (R47), Pull-up 4,7 kΩ (R46) nach 3V3; nativer USB damit belegt (Flashen über UART-USB, dann OTA) |
| 19 | Rücklesen der 595-Kette (QH' von U5 über R78 1 kΩ) | Firmware schiebt 32 Bit nach und vergleicht |
| 48 | Rücklesen A zur CPU (J1-10, CPU-Seite von K5) | Teiler 100k/200k (R79/R80); eigene Antworten nicht zu sehen -> JP1 gezogen oder K5 hängt -> Bypass. RGB-LED des Klons flackert dabei (harmlos) |
| 3 | Touch-INT (FT6336U, aktiv low) | Strapping nur für JTAG-Auswahl per eFuse (ab Werk ohne Wirkung) → als Eingang unkritisch |
Nicht benutzen: 46 (Strapping; high beim Booten verhindert den Download-Modus), 44 (U0RXD, USB-UART-Brücke),
35–37 (PSRAM). Strapping-Pins 0 und 45 nur mit festem Boot-Pegel belegt
(0: Pull-up HIGH, 45: Pull-down LOW).

## 595-Kette (U2 → U3 → U4 → U5, 4 Byte per SPI, dann RCLK)
| 595 | Q0–Q3 | Q4–Q7 | Byte |
|---|---|---|---|
| U2 | OK1 = S1 Normal (Zeile 11 × Spalte A) | OK2 = S4 Programm (Zeile 11 × B) | S1 + 16·S4 |
| U3 | OK3 = S2 reduziert (Zeile 17 × A) | OK4 = S5 Neigung (Zeile 17 × B) | S2 + 16·S5 |
| U4 | OK5 = S3 Trinkwasser (Zeile 22 × A) | OK6 = S6 Niveau (Zeile 22 × B) | S3 + 16·S6 |
| U5 | Q1 Pumpe HK A, Q2 Pumpe HK B (OK7, Zeile 16 × B1/B2) | frei | 2·A + 4·B |
Qn = Bit n des Codes; Spalte A Bit 0 = X4-26 … Bit 3 = X4-23, Spalte B Bit 0 = X4-12 … Bit 3 = X4-15.
Pumpen: Bit = 1 heißt Abschalt (Kontakt zu).

Kodierung: S1 = Einst. + 7 · S2 = Einst. + 9 · S3: 0 = aus, sonst (T−30)/2 · S4: 0 Dauernd Abschalt, 1 Normal/Abschalt,
2 Normal/Absenk, 3 Dauernd Normal, 4 Dauernd Absenk, 5 nur WW, 6–15 Diagnose 1–10 ·
S5: 0,2 0,4 0,6 0,7 0,8 0,9 1,0 1,1 1,2 1,4 1,6 1,8 2,0 2,2 2,4 2,6 · S6 = (Niveau + 12)/3.

## Teilschaltungen
### Koppelpunkt (26×)
```
 595 Qx ──[1 kΩ]──► LED (PC847-Kanal) ──► GND            ≈ 2 mA (an 3,3 V; Review 7.12.: CTR-Reserve auch für Minimal-Exemplar + Alterung)
 Zeile (X4-11/17/22/16) ── C ┤PC847├ E ──►|── Spalte J1 (CPU-Seite)      1N4148, Anode an E
```
Wirkt wie Schalter + Diode im Panel. Die Diodenkathode geht an den NO-Kontakt der Spalte: im Bypass sind die Kontakte
von der CPU getrennt, zusätzlich hält /OE (Watchdog) sie offen.
Bedarf gegen den Spalten-Pull-down der CPU (≈ 56 kΩ) ≈ 80 µA; mit 1 kΩ (≈ 2 mA LED-Strom) bleibt auch für ein
Minimal-Exemplar mit Alterung reichlich Reserve. Muster-Kanal zur Bestätigung (Messaufgabe 5).

### Bypass (5×) und Watchdog
```
 J1-Leitung (CPU) ── COM ┤K├ NC ── J2-Leitung (Platine)       Relais stromlos: durchverbunden (Original)
                          └─ NO ── ESP-Treiber (Optokoppler-Dioden bzw. Bus-Sender)
 +5 V ── JP1 (Bypass-Jumper) ── Spulen K1…K5 parallel (1 Freilaufdiode) ── Q1 (PWM, Gate ◄[100 Ω]─ GPIO38, 100k nach GND)
                                                                          └─ Q4 (Watchdog, Gate ◄ U6 1Q, 100k nach GND) ── GND
 U6 74HC123: 1A = GND, 1B = RCLK (GPIO45, 100k nach GND), 1/CLR = EN, Rext 470k (R43) nach 3V3, Cext 2,2 µF X7R (C11) -> t ≈ 0,47 s
             1Q -> Q4, 1/Q -> /OE aller 595. Monoflop 2: Eingänge an GND (gelöscht), Ausgänge offen.
```
Firmware latcht die 595 (RCLK) mindestens alle 100 ms aus der überwachten Hauptschleife. Hängt sie, kommt keine
Flanke mehr: nach ≈ 0,47 s fallen die Relais ab, /OE sperrt die 595. Ein Hardware-Reset (EN low) löscht sofort,
Software-Resets nicht (siehe oben). Rext 470 kΩ, Cext 2,2 µF X7R, Schottky D36 parallel zu Rext (Datenblatt: Entladung von
Cext beim Abschalten nicht über die Schutzdiode von Pin 15). Zeit am Muster messen (K je Hersteller 0,45 … ≈ 1).
Die PWM an GPIO38 (LEDC, Hardware) läuft auch bei hängender CPU weiter, deshalb hängt der Watchdog bewusst an RCLK.
Relais: TE/Axicom IM, THT Standard (10 × 6 × 5,65 mm, Footprint Relay_DPDT_AXICOM_IMSeries_Pitch5.08mm),
Spule 5 V, monostabil (keine bistabilen: die fallen bei Stromausfall nicht in den Bypass zurück). Datenblatt
TE 108-98001 Rev. M (Reichelt IM01GR_DB_EN.pdf):

| Typ | Ausführung | Widerstand | Leistung | Strom bei 5 V | Anzugsspannung | 5 Relais |
|---|---|---|---|---|---|---|
| IM03 | Standard | 178 Ω | 140 mW | 28 mA | 3,75 V | 140 mA |
| **IM13** | empfindlich | 234 Ω | 100 mW | 21 mA | 4,00 V | **105 mA** |
| IM23 | ultra-empfindlich | 500 Ω | 50 mW | 10 mA | 5,00 V | 50 mA – Anzug erst bei voller Nennspannung, keine Reserve |
| IM22 | ultra-empfindlich 4,5 V | 405 Ω | 62 mW an 5 V | 12 mA | 4,50 V | 62 mA – an 5 V betrieben, 0,5 V Reserve |

**Gewählt: IM03TS** (Reichelt, TE 1-1462037-8): Standardspule 5 V, 178 Ω, 140 mW, 28 mA, Anzug 3,75 V, THT Standard.
Die empfindlichen Typen sind dort nicht lieferbar. Spule ist **gepolt** (DC-polarisiertes Magnetsystem): Plus/Minus beim
Layout nach Datenblatt-Anschlussbild bzw. KiCad-Symbol anschließen.
Treiber N-FET AO3400A (verlustarm). **Stromsparen per Software (Haltestrom-Absenkung):** GPIO38 zuerst 100 % für
≈ 50 ms (sicheres Anziehen), danach PWM (LEDC, ≈ 20 kHz) mit 70 % (Prototyp: G6K hält bis 40 %, darunter Abfall) – die Spule hält weit unter der Anzugsspannung
(Abfall erst unter 0,5 V). Strom dann ≈ 15 mA je Relais statt 28 mA. Haltesicherheit am Muster prüfen (Klopftest).
Fällt der ESP aus, geht der PWM-Ausgang auf LOW → Relais fallen ab → Bypass.
**PCBA-Variante:** Omron **G6K-2F-Y** DC5 (237 Ω, ≈ 21 mA, 100 mW; Abfall < 10 % = 0,5 V), Spule gepolt:
**Pin 1 = +** (RELP), **Pin 8 = −** (RELN), am Datenblatt geprüft (9.12.2026). Pads asymmetrisch
(Raster 3,2/2,2/2,2 mm) -> Relais kann nicht verdreht bestückt werden. 5 Relais mit 100 % ≈ 105 mA.
Hält die PWM nicht sicher: Tastverhältnis in der Firmware anheben (bis 100 %), Nachpuls, Abfallerkennung über IO48.

### Mitlesen Zeilen, Panel-Spalten, LEDs, Bus (16×)
```
 X4-Leitung ──[100 kΩ]──┬── GPIO        5 V → 3,3 V; 4,5 V → 3,0 V; RC ≈ 67 kΩ · 10 pF < 1 µs
                     [200 kΩ]
                       GND              zugleich Pull-down der Panel-Spalten (300 kΩ), solange das Relais angezogen ist
```
Stromlos (ESP-Schutzdiode an 0 V) belastet ein Teiler die Leitung mit ≈ 100 kΩ (Bus mit 6–7 kΩ Pull-up: ≈ 4,7 V).

### Bus-Brücke (je Seite 1× Senden, 1× Empfangen) – Stand v5.3 (= Netzliste gen_pcb.py)
Gemessen 5.12.: 5-V-Bus (Ruhe 5,1 V, Low 0 V). B = X4-9 sendet die CPU, A = X4-10 antwortet die Schaltuhr
nach ≈ 0,2–0,3 ms. Ohne Schaltuhr bleiben A und B auf 5 V -> Pull-ups sitzen auf dem CPU-Board.
K5 trennt beide Leitungen auf; in Ruhe verbinden die NC-Kontakte J1 und J2 1:1 (Bypass).
```
 A zur CPU:     GPIO17 (TX1, invertiert) ──[1 kΩ]──┬── B Q2 (BC547/MMBT3904)  C ── K5-A NO ── COM ── J1-10
                                                [100 kΩ] GND                    E ── GND
 B von der CPU: J1-9 ── K5-B NC ──┬──[100 kΩ]──┬── GPIO16 (RX1)
                                  │         [200 kΩ] GND
 B zur Uhr:     GPIO21 (TX2, invertiert) ──[1 kΩ]──┬── B Q3  C ── K5-B NO ── COM ── J2-9
                                                [100 kΩ] GND
                +5 V ──[4,7 kΩ R7]── K5-B NO (Pull-up nur bei angezogenem Relais an der Leitung)
 A von der Uhr: J2-10 ──┬──[100 kΩ]──┬── GPIO47 (RX2)
                        │         [200 kΩ] GND
                +5 V ──►|── PU10 ──[4,7 kΩ R8]── J2-10      D3 Schottky (sperrt bei stromlosem Board)
                              └───[100 kΩ R77]── J2-9       hält B der Uhr während der Relais-Umschaltung definiert
```
Die Firmware muss Abfragen der CPU sofort (im Empfangs-Interrupt) beantworten.
**UART-RX ohne internen Pull-up:** `uart_set_pin()` (auch Arduino `Serial1.begin()`) schaltet am RX-Pin den internen
Pull-up (≈ 45 kΩ) ein; gegen den Teiler (66,7 kΩ Quelle) läge Bus-Low dann bei ≈ 1,97 V (zwischen VIL und VIH).
Danach `gpio_set_pull_mode(16/47, GPIO_FLOATING)`; alle Teiler-Pins ohne Pull konfigurieren (Review 7.12.).

## Stromversorgung und Fehlersicherheit
- **Versorgung: Netzteilmodul auf der Platine** – Mean Well **IRM-03-5** (Reichelt; THT, vergossen, 5 V / 600 mA / 3 W,
  KiCad-Footprint Converter_ACDC_MeanWell_IRM-03-xx_THT; Maße und Pinbelegung vor dem Layout am Datenblatt prüfen).
  Verworfen: IRM-02-5 (nur 400 mA), 10ACFE2W_05S3.6 (offene Platine, viele 230-V-Bauteile extern).
  - 600 mA geben Reserve über typisch 0,15–0,25 A; WLAN-Spitzen puffert zusätzlich der 470-µF-Elko.
  - **230-V-Eingang:** Schraubklemme 2-pol. RM 5,08 mm (L, N), dahinter Feinsicherung T 500 mA im Halter
    (Mean Well verlangt eine Sicherung vor dem Modul), optional Varistor 275 V (S07K275) über L/N.
  - Abgriff intern an der 230-V-Versorgung der Regelung (hinter deren Netzschalter/Sicherung). Board ist damit
    genau dann an, wenn die Regelung Netz hat. Die 7 V AC der Schaltuhr werden **nicht** genutzt.
  - **Isolation auf der Platine (Pflicht):**
    - Primärbereich (Klemme, Sicherung, Varistor, AC-Pins des Moduls) räumlich abgesetzt in einer Ecke.
    - Kriech-/Luftstrecke primär ↔ sekundär (und ↔ Befestigungslöcher, IDC, Gehäuse) **≥ 6 mm** (verstärkte
      Isolierung 230 V); L ↔ N ≥ 2 mm (DRC-Regel L_N, Funktionsisolierung hinter der Sicherung).
    - **Frässchlitz** (≥ 2 mm breit, Edge.Cuts) zwischen AC- und DC-Pins des Moduls und entlang der Grenze
      primär/sekundär; unter dem Modul keine Leiterbahnen oder Kupferflächen.
    - Keine Masseflächen im Primärbereich (Keepout-Zone auf allen Lagen), Leiterbahnen 230 V ≥ 1 mm breit.
    - Siebdruck: Warnsymbol und „230 V~“ an Klemme und Primärbereich.
    - **Isolierfolie** (z. B. Polyimid/PET ≥ 0,1 mm) unter der Platine zum CPU-Board bzw. Gehäuse, mindestens unter
      dem Primärbereich; Lötseite der THT-Pins (X1, Sicherung) zeigt sonst ungeschützt nach unten (Review 6.12.).
- **Stromsparend (Vorgabe):**

  | Verbraucher | Strom | Maßnahme |
  |---|---|---|
  | ESP32-S3 | ≈ 40–100 mA, WLAN-Spitzen bis 500 mA | Modem-Sleep, WLAN nur bei Bedarf; Spitzen puffern (470 µF an 5 V) |
  | 5 Relais angezogen | 140 mA, mit PWM-Halten ≈ 75 mA | IM03, Haltestrom-Absenkung (s. Bypass) |
  | 26 PC847-LEDs | ≤ 52 mA (nur gesetzte Bits; je 595 ≤ 17 mA) | 1 kΩ ≈ 2 mA je LED |
  | E-Paper + Touch | Stand ≈ 0,1 mA, Umschalten kurz einige mA, Touch aktiv 4,3 mA | Touch-Abfrage selten (z. B. 20 Hz), Display nur bei Änderung |
  | Teiler, 595 | < 2 mA | – |
  | **Summe typisch** | **≈ 0,15–0,25 A bei 5 V (≈ 1 W)** | |
- 74HC595 und die ESP-Seite laufen mit 3,3 V aus dem DevKit, Relais (FET-Treiber) und Bus-Pull-ups mit 5 V.
  Abblockung: je 100 nF an jedem IC, 470 µF an 5 V, 10 µF an 3,3 V.
- **Ziel: ESP-Board stromlos oder abgestürzt = Regelung wie original.** Relais fallen ab (NC = Bypass) – bei
  Absturz/Hänger über den Watchdog U6 nach ≈ 0,45 s, bei Reset sofort; JP1 gezogen erzwingt den Bypass dauerhaft.
  Alle ESP-Treiber (Optokoppler-Kontakte, Bus-Sender) hängen an den NO-Kontakten und sind im Bypass abgetrennt.
  PC847 sind stromlos passiv (deshalb kein 74HC4066). Bus-Pull-up R8 über Schottky abgetrennt.
  Rest: die Teiler 100k/200k (je ≈ 100 kΩ in den stromlosen ESP, ≤ 50 µA) – für die Regelung unkritisch.

## Stückliste
| Teil | Anzahl |
|---|---|
| ESP32-S3-DevKitC-1 N16R8 | 1 |
| E-Paper Good Display GDEY031T10-T21 (3,1", 240×320, UC8253, Touch FT6336U) + Adapter ESP32-FTS02-CV031 (P3 auf 0,47 Ω!) | 1 |
| 74HC595 | 4 |
| PC847 bzw. LTV 847 (pinkompatibel, Reichelt) | 7 |
| Netzteilmodul Mean Well IRM-03-5 (THT, 5 V / 600 mA) | 1 |
| Schraubklemme 2-pol. RM 5,08 mm (230 V) | 1 |
| Sicherungshalter TR5/5×20 + Feinsicherung T 500 mA | 1 |
| Varistor S07K275 (optional) | 1 |
| 1N4148 | 26 |
| Relais TE/Axicom IM03TS (5 V, 140 mW, THT; Reichelt, TE 1-1462037-8), PCBA: Omron G6K-2F-Y | 5 |
| AO3400A (N-FET, SOT-23): Q1 PWM, Q4 Watchdog | 2 |
| 74HC123 (Watchdog U6) + Rext 470 kΩ + Cext 2,2 µF X7R + Schottky D36 | 1 |
| Stiftleiste 1×2 + Jumper (JP1 Bypass) | 1 |
| R 47 Ω (SCK/MOSI zum Display) | 2 |
| 1N4148 (Freilauf Relais, eine für alle Spulen) | 1 |
| BC547 | 2 |
| R 1 kΩ (PC847-LEDs 26, Basen Q2/Q3 2, Rücklesen R78 1) | 29 |
| R 100 kΩ | 16 Teiler + 6 (Gates Q1/Q4, Basen Q2/Q3, RCLK-Pull-down, R77 Bus B) = 22 |
| R 470 kΩ (Rext) | 1 |
| R 47 Ω (3V3 zu den Fühlern) | 1 |
| R 200 kΩ | 16 |
| R 4,7 kΩ (Pull-ups Bus) | 2 |
| BAT43/BAT54 (Schottky vor R8, Watchdog D36, Klemmdioden 1-Wire D37/D38) | 4 |
| C 100 nF (je IC, C13 am Fühlerstecker) | 10 |
| Elko 470 µF / 10 V (5 V), 10 µF (3,3 V) | 1 + 1 |
| J3 Erweiterung (Display, I2C): Wannenstecker 2×7 (14-pol., 90°, WSL 14W) + 14-pol. IDC-Flachband; Adapterseite 2×20-Stiftleiste in der Pi-Buchse, 14 Adern angelötet (Belegung NOTES.md) | 1 |
| 26-pol. Wannenstecker | 2 |
| J4/J5 DS18B20: Grundleiste MCV 1,5/3-G-3,5 (stehend) + Stecker FMC 1,5/3-ST-3,5, R 4,7 kΩ + R 100 Ω | 2 + 2, 1 + 1 |
| 26-pol. IDC-Kabel kurz (J2 → X4 Platine) | 1 |
Entfallen gegenüber v4: X3-Stecker, Panel-Ansteuerung, Schaltuhr-Einsatz/X1-Kontakte, LED-Teiler (optional).

## Firmware-Eckpunkte (aus BUSPROTOKOLL.md)
- Abfragen der CPU sofort im RX-Interrupt beantworten (Uhr antwortet nach 0,2–0,3 ms); bekannte Abfragen: 0F 7F, 0F 45, 0F 64..67.
- Relais erst anziehen, wenn die Firmware antwortet; Watchdog lässt sie abfallen. Sonst Störungsblinken nach ≈ 25–55 s.
- Vorrang: geänderte Kanalantwort der Uhr bzw. geänderte Panel-Spalten übernehmen.
- Codierung lesen aus 1F 64..67 beim Start; setzen über 0F 7F -> 84, danach Rücklesen 0F 67..64 (je 2×, ≈ 20 s) beantworten.
- Warmwasser sofort stoppen: Kanal 0x44 aus genügt nicht für eine laufende Ladung -> zusätzlich S3-Code 0 ausgeben.
- Codierung 23 beachten (S3-Skala 32–60 bzw. 52–80 °C). Codierung der Regelung vor Inbetriebnahme notieren.

### Pflichtregeln aus der Hardware (Reviews 7.12.2026)
- **SPI ohne Chip-Select an den 595:** Jede Display-Übertragung schiebt Müll in die Kette. Watchdog-Kick = immer atomar
  „4 Bytes schreiben, dann RCLK“, per Mutex gegen den Display-Treiber verriegelt. 595 mit ≤ 1–4 MHz, Treiberstärke IO11/12 klein.
- **Rücklesen J1-10 (IO48):** Nach dem Anziehen und alle 10 s ein Prüfimpuls (≈ 40 µs Low über Q2 in einer Buspause);
  fehlt er an IO48, ist JP1 gezogen oder K5 zieht nicht an -> Bypass, Zustand „JP1 gezogen?“, Neuversuch je Minute.
  Antworten selbst taugen nicht als Echo: Bei gezogenem JP1 kommt die Uhrantwort über NC gleichzeitig und gleich an IO48 an.
- **Rücklesen:** QH' von U5 liegt über R78 1 kΩ an IO19 – nach dem Schreiben 32 Bit nachschieben und vergleichen;
  Abweichung -> Bypass.
- **UART-RX:** internen Pull-up an IO16/IO47 nach `uart_set_pin`/`begin` abschalten (siehe Bus-Brücke). ISR im IRAM,
  RX-FIFO-Schwelle 1 (Standard-Timeout ≈ 8 ms bei 1200 Bd wäre zu spät), Bus-Task auf dem Kern ohne WLAN.
- **Relais umschalten** direkt nach einem Matrix-Scan-Burst (Zeilen IO4–7 beobachten), nicht mittendrin (sonst kurz S4 = 0).
- **Codierung schreiben** (0F 7F -> 84) nur im geschützten Expertenmodus, mit Bereichsprüfung und vorher gesicherter
  Original-Codierung: Bypass/Watchdog machen eine dauerhaft gespeicherte Codierung nicht rückgängig.
- **Bypass-Zustand:** RCLK nicht triggern (Opto-LEDs aus, keine Alterung). OTA-Updates nur im Bypass.
- **Start:** Übernahme erst einige Sekunden nach dem Booten; nach mehreren Resets kurz hintereinander im Bypass bleiben
  (Zähler im RTC-RAM). Störungsblinken (IO8/IO18) erkannt -> Bypass.
- **Kein automatischer Light-Sleep** (LEDC/UART am APB-Takt). IO20: USB-Serial-JTAG abschalten, nativen USB-Port nie stecken.
- **Spalten abtasten** spät im Zeilenfenster (≥ 0,5 ms nach der Flanke; auf der Uhrseite nur 300 kΩ Pull-down).

## Messaufgaben
1. ~~A/B: Pegel, Richtung, Pull-ups~~ – erledigt: 5-V-Bus, B = CPU (X4-9), A = Schaltuhr (X4-10), Pull-ups auf dem CPU-Board.
2. ~~Verhalten ohne Antwort~~ – erledigt: Störungsblinken nach ≈ 25–55 s (BUSPROTOKOLL.md), kein Buscode.
3. ~~0F 45 Gegenprobe~~ – erledigt: Bits je Kanal, Wirkung von HK A und WW nachgewiesen.
4. ~~Busmitschnitt mit Bedienung der Uhr~~ – erledigt (Uno-Mitleser): Abfragen, Programmieren, Codierebene, Diagnose 1–10.
5. ~~Spalten-Pull-down~~ – gemessen 7.12.2026: ≈ 56 kΩ ohmsch an X4-26 und X4-12 -> Bedarf ≈ 80 µA. Review 7.12.: CTR 50 % gilt erst bei 5 mA; bei ≈ 1 mA und gesättigtem Transistor bleibt für ein Minimal-Exemplar nur Faktor ≈ 1,5 -> Vorwiderstand 1 kΩ (≈ 2 mA). Muster-Kanal zur Bestätigung.
6. **Offen, mit dem Prototyp:** tolerierte Antwortverzögerung der CPU; Bitlage 20A/20B in 1F 25.
7. Nebenbei: gelegentlicher 4,5-ms-Puls auf Spalte A0 vor dem Scan – Herkunft.
