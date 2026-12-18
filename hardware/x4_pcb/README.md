# ESP32-S3 X4-Board v2.3 – Platine (Einschub in der Trimatik)

**v2.2 (7.12.2026, Schaltplan v5.3):** J4/J5 für 2 × DS18B20 (1-Wire an IO20, 4k7 Pull-up R46, 100 Ω R47) an der Vorderkante
(Phoenix MCV 1,5/3-G-3,5 stehend + Push-in-Stecker FMC 1,5/3-ST-3,5, Stecker von oben; nichts ragt über die Vorderkante); Zeile X4-16 dafür 2,6 mm nach hinten, Opto-Block 0,6 mm nach rechts.

**Stand 7.12.2026 (v2.1):** Review-Befunde eingearbeitet (Schaltplan v5.2): ESP-Treiber an den NO-Kontakten der Relais,
Hardware-Watchdog U6 (74HC123) für Relais und /OE, Bypass-Jumper JP1, Teiler 100k/200k, LED-Leitungen X4-19/20 an IO8/IO18,
Touch-SCL an IO0, RCLK an IO45, 47 Ω in SCK/MOSI zum Display.
Entworfen nach Schaltplan v5.3 (`../schaltplan/esp32_x3_schaltplan.md`), automatisch geroutet,
DRC und Netzprüfung siehe unten. Zwei Varianten, beide v2.3, DRC 0/0, Netzliste OK:
**Handlöt-Variante** (`x4board.kicad_pcb`, Fertigungsdaten `fab/`) und **Bestückungsvariante PCBA** (`x4board_pcba.kicad_pcb`,
`fab_pcba/`, SMD für einen Bestückungsservice). v2.3 trägt fälschlich den Aufdruck „v2.2“. DevKit-Klon nachgemessen (siehe „Annahmen“).

**143 × 100 mm** für den freien Einschub über dem CPU-Board: B = 143 mm (max. 143,5; mit Dummy geprüft, Hinterkante mit allen Kabeln),
A = 100 mm Tiefe. Links und rechts je **5 mm ohne Bauteile und ohne Kupfer** (Kunststoff-Führungsschienen 4 mm + 1 mm Reserve).
**Dicke 1,6 mm** (Standard; Dummy mit 1,5 mm hat in der Nut leichtes Spiel, Kunststoffnoppen in der Nut klemmen). Lichte Höhe 50 mm, also unkritisch (höchstes Teil: C1 bzw. DevKit auf Buchsenleisten, < 20 mm).
v1.0 (140 × 128 mm, J1/J2 an der Unterkante) ist verworfen.

2 Lagen, Masseflächen beidseitig. THT außer Q1/Q4 (AO3400A, SOT-23), allen Widerständen (**1206**, Handlöt-Pads) und
allen Dioden (LL4148 / BAT43 im MiniMELF-Gehäuse auf 1206-Pads, Pad 1 = Kathode). Versorgung nur über PS1.
LL4148 = 1N4148, BAT43 statt BAT85 (beide 30 V / 0,2 A).
Bestückungsdruck: an jedem Bauteil Kennung und Wert (bei 1206 daneben).
Ansehen: `fab/render_beschriftung.png` (Draufsicht ohne 3D-Bauteile) bzw. `fab/bestueckung.pdf`.

## Aufteilung (Draufsicht, Hinterkante oben)

| Bereich | Lage auf der Platine |
|---|---|
| 230 V: X1 steckbar (L, N; Phoenix MSTBVA 2,5/2-G-5,08 stehend + Stecker MVSTBR 2,5/2-ST-5,08, Leiter 90° = flach nach hinten), Sicherung F1, Varistor RV1 | hinten links: X1 stehend nahe der Hinterkante (Stecker von oben), F1 und RV1 davor |
| Netzteil PS1 IRM-03-5 | links hinter X1, längs: AC-Pins hinten, Ausgang vorne. Frässchlitz (2 mm) rechts neben X1/F1/RV1, darunter und unter dem Modul zwischen NC-Pin und Ausgang, ≥ 6 mm Abstand (DRC-Regel), keine Massefläche, Sperrflächen ≥ 6,5 mm |
| J3 Erweiterung (Display, I2C; 2×7), J2 „→ X4 Platine“, J1 „CPU“ (je 2×13), alle gewinkelt (WSL 14W / 26W), Kabel nach hinten | an der Hinterkante rechts vom 230-V-Block: J3, J2, J1 (J1 über dem X4-Stecker des CPU-Boards, ab v2.2) |
| Relais K1–K5, Q1/Q4/D1/R1/R2/R42 | in einer Reihe direkt vor J1/J2, Treiber rechts daneben |
| JP1 „Bypass“ (Jumper in der Spulenversorgung: gezogen = Relais können nicht anziehen = Original) | vor K5 |
| Bus-Brücke (2 × BC547, BAT43, 2 × 4k7), R9 | hinter dem DevKit (nur flache Teile) |
| Watchdog U6 (74HC123) mit R43/C11/C12 | zwischen Optokoppler-Block und DevKit |
| 3 Zeilen je 74HC595 + 2 × LTV847 (X4-11/17/22) mit 1k und 1N4148 | Mitte |
| Zeile X4-16 (U5 + OK7) | links vorne, vor dem Netzteil |
| J4/J5 DS18B20 (je 1 3V3 · 2 DQ · 3 GND, parallel), R46/R47 | Vorderkante links (gegenüber J1–J3), Stecker von vorne |
| DevKit (2 × Buchsenleiste 1×22) | rechts vorne, um 180° gedreht: **Antenne ragt über die Vorderkante**, USB zeigt nach hinten. J1-Reihe des DevKit (3V3, RST, 4 …) rechts, J3-Reihe (G, TX, RX …) links |
| Teiler 100k/200k (16 Paare, 1206) | unter dem DevKit zwischen den Buchsenleisten |
| C1 470 µF, C2 10 µF, C8 | links neben dem DevKit |

## Belegung

- **J1/J2:** Pin n = X4-Pin n. Aufgetrennt über die Relais (Ruhe = durchverbunden): K1 = 26+25, K2 = 24+23,
  K3 = 12+13, K4 = 14+15, K5 = 10+9. Relais-Kontakte: COM an J1 (CPU), NC an J2 (Platine), NO an den ESP-Treiber
  (Optokoppler-Dioden, Bus-Sender A). Ausnahme Bus B (X4-9): COM an J2 (Schaltuhr), NC an J1, NO am Sender Q3.
- **Watchdog:** Spulenstrom über Q1 (PWM an GPIO38) und Q4 (U6 1Q) in Reihe. U6 wird von RCLK (GPIO45) retriggert,
  fällt nach ≈ 0,45 s ohne Flanke ab (Relais aus, /OE der 595 hoch); EN (Reset) löscht sofort.
- **Relais Axicom IM bzw. G6K-2F-Y (PCBA; Draufsicht, Pin 1 = + am Datenblatt bestätigt 9.12.2026):** Spule 1 = +5 V, 8 = Drain Q1; Kontakt A COM 3 / NC 2, Kontakt B COM 6 / NC 7
  (Datenblatt TE 108-98001). Eine Freilaufdiode D1 für alle fünf
  parallelen Spulen.
- **Relais an GPIO38** fest (Klon geprüft). Die RGB-LED des Klons hängt an GPIO48, das J1-10 zurückliest: **Lötbrücke „RGB“ auftrennen**, sonst stört die LED das Rücklesen.
- **J3 Erweiterung (2×7, Display und I2C-Teile wie eine RTC, Regeln und Erweiterungsplatine: [`ERWEITERUNG_J3.md`](ERWEITERUNG_J3.md)):** 1 3V3 · 2 GND · 3 SCK (47 Ω) · 4 GND · 5 MOSI (47 Ω) · 6 CS (IO10) · 7 D/C (IO9) · 8 BUSY (IO14) ·
  9 RST (EN) · 10 GND · 11 SDA (IO43) · 12 SCL (IO0) · 13 GND · 14 Touch-INT (IO3).
  Adapterseite (Stiftleiste 2×20 in der Pi-Buchse): Ader 14 an **P1-35** (TP_INT).
- GPIOs wie in `../schaltplan/esp32_x3_schaltplan.md`; IO19 liest die 595-Kette zurück (QH' U5 über R78), IO20 = 1-Wire; IO48 liest J1-10 (A zur CPU) über R79/R80 zurück; frei bleiben 35–37 (PSRAM), 44 (USB-UART-Brücke) und 46.

## Annahmen – vor der Bestellung prüfen

1. **DevKit-Klon (gemessen 7.12.2026):** 28 × 57,15 mm + Antenne ≈ 6 mm, **Stiftreihen 25,1–25,2 mm** (`DK_ROW` 25,15,
   nicht 25,4!), Pin 1 an der Antennenseite, USB hinten, 2 × 22 Pins, Pinbelegung wie
   ESP32-S3-DevKitC-1 (links 3V3, 3V3, RST, 4 … 14, 5V, G; rechts G, TX, RX, 1, 2, 42 … 19, G, G).
   Abweichender Reihenabstand → `DK_ROW` in `gen_pcb.py` ändern und neu erzeugen.
2. **Antenne:** Pin 1 sitzt 2 mm vor der Vorderkante; das DevKit ragt damit ≈ 5,9 mm über die Vorderkante
   (5–10 mm Überstand frei, nachgemessen).
3. **IRM-03-5:** Footprint aus der KiCad-Bibliothek (Pins 1 AC/L, 3 AC/N, 5 NC, 14 −Vo, 16 +Vo); Review 7.12.:
   Pinbild gegen das Datenblatt (Bottom View, nachgerechnet) geprüft, nicht gespiegelt.
4. **USB am DevKit** zeigt nach hinten: dahinter stehen nur flache Teile (Bus-Brücke, Relaistreiber), der Stecker
   kann aber an J2 bzw. dessen Flachkabel stoßen – Winkelstecker oder J2-Kabel zum Flashen abziehen (später OTA).

- **DS18B20 an J4/J5:** Belegung in Draufsicht (Vorderkante vorn): links eckiges Pad = 3V3, Mitte DQ, rechts GND. **Der Aufdruck auf der Unterseite ist seitenverkehrt**, nach Aufdruck angeschlossen wären die Fühler verpolt. Feine Adern (AWG 28–26) mit Aderendhülsen 0,25 mm² (Ader doppelt umlegen) in die Push-X-Stecker; nicht verzinnen.
- **Einbau:** Isolierfolie (PET/Polyimid ≥ 0,1 mm) unter die Platine, mindestens unter den 230-V-Bereich.
- **IO43 (Touch-SDA) = U0TXD:** Der Boot-ROM gibt beim Start sein Log darauf aus. Ohne SCL-Takt (IO0 bleibt HIGH) sieht
  der Touch-Controller nur START/STOP-Bedingungen, das ist harmlos. Wer es sauber will: ROM-Log per eFuse
  (UART_PRINT_CONTROL) oder `esp_rom` abschalten.

## Messpunkte v2.3 (ohne eigene Prüfpunkte)

| Signal | Abgriff (Oberseite) |
|---|---|
| alle X4-Signale | zusätzlicher 26-pol. IDC-Pfostenstecker auf das Flachkabel an J1/J2 crimpen (bewährt bei den X4-Messungen) |
| GND (Oszi-Masseklemme) | J4/J5 Pin 3 = **rechtes** Pad in Draufsicht (Pin 1 = eckiges Pad links = 3V3). **Aufdruck auf der Unterseite ist seitenverkehrt!** |
| 5 V / Relais-Plus | JP1 Stift 1 / Stift 2 (Jumper gezogen: Multimeter mA dazwischen = Spulenstrom) |
| Relais-Minus (Drain Q1) | D1 Anode; Relais-Plus = D1 Kathode |
| Watchdog | U6 Pin 13 (1Q -> Q4), Pin 4 (/OE); RCLK an R9.1 |
| 595 | U2 Pin 14 (MOSI), Pin 11 (SCK); QH' an R78.1 |
| A zur CPU / A von der Uhr | R79.1 / R36.1 |
| B von der CPU / B zur Uhr | R34.1 / R77.2 |
| GPIOs | Lötstellen der DevKit-Stiftleisten |

**Achtung Versionsaufdruck:** Platinen v2.3 tragen auf der Unterseite den Aufdruck **„v2.2“**. Erkennbar an
**R79/R80** (erst ab v2.3). Am besten mit Lackstift „2.3“ kennzeichnen.

## Neu erzeugen

`./make_fab.sh` → `gen_pcb.py place` → Freerouting 1.9 (≈ 40 min) → `gen_pcb.py finish` → DRC →
`check_nets.py` → Gerber, Bohrdaten, Renderings, PDF. Mit `SKIP_ROUTE=1 ./make_fab.sh` nur die Ausgabe
aus der vorhandenen `x4board.kicad_pcb`. `.kicad_pcb` nie von Hand ändern, Quelle ist `gen_pcb.py`.

`check_nets.py` prüft die Platine unabhängig vom Generator gegen den Schaltplan (X4-Durchgang, Relais-Kontakte,
alle 26 Koppelpunkte, Teiler, 595-Kette, Bus-Brücke, J3, Netzteil).

## Bestücken

1. SMD: Q1/Q4 (AO3400A), alle Widerstände (1206) und Dioden (MiniMELF, Kathodenring zu Pad 1 / Strich im Druck),
   zuerst die Teiler unter dem DevKit.
2. Flach nach hoch: Keramik-C, IC-Sockel (Kerbe oben),
   BC547, Elkos (Polarität), Relais (Markierung = Pin 1), Wannenstecker (Nase beachten), Buchsenleisten DevKit,
   Klemmen, Sicherungshalter, Varistor, Netzteilmodul.
3. **Vor dem ersten Netzanschluss:** Durchgang J1 ↔ J2 an allen 26 Pins messen (Relais stromlos = alles durch),
   Widerstand L/N gegen GND (unendlich), 5 V und 3V3 gegen GND (kein Kurzschluss). Erster Test ohne DevKit
   und ohne Kabel an J1/J2, nur mit 230 V an X1 (Trenntrafo empfohlen): 5 V an C1 messen.

## Bestückungsvariante (PCBA)

**Komplett SMD** bis auf die Steckverbinder J1–J5 (gewinkelte Wannenstecker), X1, die DevKit-Buchsenleisten, JP1 und das
Netzteil PS1 (IRM-03-5 THT). Diese THT-Teile werden von Hand gelötet, falls der Bestückungsservice nur SMD bestückt
(Kaufhilfe: Liste „PCBA-Variante“ in `../bestellliste/BESTELLLISTE_REICHELT.md`, Schnellerfassung
`../bestellliste/bestellliste_reichelt_pcba.csv`).

Fertigungsdaten in `fab_pcba/`: Gerber + Bohrdaten (`x4board_gerber.zip`, `gerber/`), Bestückungsplan `bestueckung.pdf`,
Stückliste `bestueckung/x4board_bom.csv` (Hersteller + Herstellerteilenummer, Typ SMD/THT) und Positionsdatei
`bestueckung/x4board_pos.csv` (mm, Drehung wie im KiCad-Layout, Oberseite). Erzeugt von `gen_bom.py`.
Je nach Anbieter weichen die Drehwinkel einzelner Gehäuse (SOIC, SOT-23, Relais) von der KiCad-Konvention ab:
**in der Vorschau des Anbieters Lage und Polarität aller gepolten Teile prüfen** (Dioden: Ring = Kathode = Pad 1,
C1 „+“, Q1–Q4, ICs Pin 1, Relais Pin 1 = Spule +).

| Teil | PCBA-Variante |
|---|---|
| PS1 | Mean Well **IRM-03-5** (THT, wie Handvariante, selbst löten) |
| K1–K5 | Omron **G6K-2F-Y** DC5 (237 Ω / 100 mW, gepolt, Belegung = Axicom IM, Datenblatt K106-E1-11 geprüft) |
| OK1–OK7 | Lite-On **LTV-847S** (SMD-16, DIP-Raster) |
| U2–U5 / U6 | 74HC595D / 74HC123D (SO-16) |
| Q2, Q3 | MMBT3904 (SOT-23) statt BC547 |
| F1 | JDT JFC2410-0500TS, träge 500 mA 250 VAC, 2410 (Footprint NANO2 451/453) |
| RV1 | TDK CU4032K275G2 (4032, Footprint selbst erstellt nach TDK: Pads 2,8 × 3,5, Mitte ±4,65 mm) |
| C1 | 470 µF 25 V Hybrid-Polymer Panasonic EEHZK1E471P, 10 × 10,2, 125 °C / 4000 h (hochkant neben dem DevKit) |
| C2 / C11 | 10 µF 25 V X7R 1206 / 2,2 µF 50 V X7R 1206 |
| R43 / R50–R75, R78 | 470 kΩ / 1 kΩ 0805 |
| 200k / 47 Ω | 0805 |
| Widerstände sonst | 0805, 1 % |
| Schaltdioden | 1N4148W (SOD-123) |
| Schottky D3 | BAT54GW (SOD-123; 30 V, 0,4 V @ 10 mA, 2 µA @ 25 V) |
| 100 nF | 0805 X7R 50 V |
| Q1 / Q4 | AO3400A (SOT-23) |

Die vollständige Liste mit Herstellerteilenummern steht in `fab_pcba/bestueckung/x4board_bom.csv`.

230-V-Block der PCBA-Variante: X1 hinten links (L links), F1 senkrecht darunter, RV1 quer daneben, IRM-03-5 (THT) darunter
an derselben Stelle wie in der Handvariante (Pin 1 bei x 8,8 / y 28,8, AC-Pins links). AC- und DC-Pins des Moduls liegen
17,8 mm auseinander; Sperrflächen halten
Leiterbahnen und Masseflächen ≥ 6 mm vom AC-Kupfer, unter dem Modul (rechte Hälfte) nichts. **Frässchlitz 2 × 17 mm**
(x 28–30, y 9–26) zwischen RV1/F1 und J3/C10 (v2.2, Reserve gegen Staub/Feuchte im Heizraum): Kriechweg RV1 → J3 vorher
≈ 6–8 mm, jetzt > 15 mm. Geprüft mit KiCad-Regeln Luft- und Kriechstrecke primär ↔ sekundär ≥ 6 mm (beide Varianten
ohne Verstoß; engste Stelle PCBA: LF-Bahn/RV1 zur GND-Fläche 6–8 mm).
**(Historisch, SMD-Modul entfällt) IRM-03-5S-Footprint geprüft (7.12.2026, Datenblatt IRM-03-SPEC 2025-08-08, „Recommended PCB layout“ SMD):**
Pinfolge (1, 3, 5, 10–13 / 26, 24, 22, 17–14), Raster 2,54 und Pads 2,03 × 1,5 mm stimmen. Abweichung: KiCad setzt die
Padreihen auf ±14,35 mm, Mean Well empfiehlt Padmitten 28,07 mm auseinander (außen 30,1). Beine 28,9 mm Spitze–Spitze,
Fuß 1,5 mm -> mit KiCad-Maß läge der Fuß 0,385 mm mit der Ferse neben dem Pad (Pad 0,9 mm über die Spitze hinaus),
mit Datenblattmaß liegt er ganz auf dem Pad (0,6 mm Zehe). gen_pcb.py rückt die Pads daher auf ±14,035 mm.
Gegenprüfung: Datenblattstände 2022-02-28 und 2025-08-08 identisch (30,1 / 28,07 / 2,03; 30,1 − 2,03 = 28,07, also
Padmittenabstand, Zollangabe 1,1" passt). KiCad-Footprint seit 2017 geometrisch unverändert (GitLab-Historie, master
2026 ebenfalls ±14,35) -> vermutlich 28,07 als 28,7 gelesen. Kein Fehler, der Lötung verhindert, aber schwächere Ferse.
**Varistor-Pads geprüft (7.12.2026, TDK-Datenblatt CU4032K275G2, S. 4):**
Bauteil 10,2 × 8,0 × 4,5 mm, Anschluss AL 1,5. Empfohlene Pads A = 3,5 (Höhe), B = 2,8 (Länge), C = 6,5 (Abstand).
Das angegebene D = 10,1 widerspricht B + C + B = 12,1 (stammt von der Bauform 3225 mit C = 4,5) -> C maßgeblich.
Vorher 2,6 × 8,4 an ±4,5 (viel zu hohe Pads), jetzt 2,8 × 3,5 an ±4,65.

Erzeugen: `X4_VARIANT=pcba ./drc.sh && X4_VARIANT=pcba SKIP_ROUTE=1 ./make_fab.sh`
-> `x4board_pcba.kicad_pcb`, Fertigungsdaten in `fab_pcba/` (Gerber-ZIP, `bestueckung/x4board_bom.csv`, `bestueckung/x4board_pos.csv`).
