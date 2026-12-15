# Kaufhilfe: Teileliste Reichelt für das ESP32-X4-Board, Handlöt-Variante (Schaltplan v5.3, Platine v2.3)

Stand 12/2026. Artikelnummern von Reichelt als Kaufhilfe, Preise als Richtwert inkl. 19 % MwSt., zzgl. Versand. Verfügbarkeit und Preise vor dem Kauf im Warenkorb prüfen.
Mengen mit Reserve. Bauteile THT, außer AO3400A (SOT-23), allen Widerständen (1206) und Dioden (MiniMELF auf 1206-Pads) – ab Platine v2.0 für den Einschub 143 × 100 mm.

| Reichelt-Nr. | Bezeichnung | Verwendung | Menge | Einzel € | Summe € | Hinweis |
|---|---|---|---:|---:|---:|---|
| `MW IRM-03-5` | AC/DC-Modul 5 V / 600 mA, THT | Versorgung 230 V → 5 V | 1 | 6.200 | 6.20 |  |
| `IM03TS` | Signalrelais Axicom IM, 5 V, 2 Wechsler, THT | Bypass-Relais K1–K5 | 6 | 1.990 | 11.94 | 1 Reserve |
| `LTV 847` | 4-fach-Optokoppler DIP-16 (PC847-kompatibel) | Panel-/Uhr-Kontakte | 8 | 0.460 | 3.68 | Ersatz für PC847 (bei Reichelt nicht geführt), 1 Reserve |
| `74HC 595` | Schieberegister DIL-16 | Treiber Optokoppler | 5 | 0.350 | 1.75 | 1 Reserve |
| `74HC 123` | Monoflop zweifach, DIL-16 (Art. 3131) | Hardware-Watchdog U6 | 1 | 0.650 | 0.65 | ab v2.1 |
| `GS 16` | IC-Sockel 16-polig | für 7× LTV 847 + 4× 74HC595 + 74HC123 | 12 | 0.070 | 0.84 |  |
| `AO3400A` | N-MOSFET 30 V 5,7 A, SOT-23 | Relaistreiber Q1 (PWM) + Q4 (Watchdog) | 3 | 0.220 | 0.66 | SMD (SOT-23), 1 Reserve |
| `BC 547B` | NPN TO-92 | Bus-Brücke | 5 | 0.060 | 0.30 |  |
| `BAT 43 SMD` | Schottkydiode 30 V 0,2 A, MiniMELF (SOD-80) | D3 vor Bus-Pull-up, D36 Watchdog, D37/D38 Klemmdioden 1-Wire | 6 | 0.050 | 0.30 | auf 1206-Pads, 2 Reserve |
| `LL4148` | Schaltdiode 75 V 150 mA, MiniMELF (SOD-80) | 26 Kontakte + Freilauf | 40 | 0.020 | 0.80 | auf 1206-Pads, ersetzt 1N4148 |
| `WAL WR12X1000FTL` | SMD-Widerstand 1206, 100 Ω, 1 %, 250 mW | Gate-Widerstand | 5 | 0.020 | 0.10 | Walsin, Art. 346639, begrenzte Stückzahl; Ersatz `SMD 1/4W 100` (5 %) |
| `WAL WR12X1001FTL` | SMD-Widerstand 1206, 1 kΩ, 1 %, 250 mW | Optokoppler-LEDs (26), Bus-Brücke (2), Rücklesen R78 | 40 | 0.020 | 0.80 | Walsin, Art. 346654; ab v2.2 1 kΩ statt 2,2 kΩ vor den LEDs (≈ 2 mA, CTR-Reserve) |
| `WAL WR12X4701FTL` | SMD-Widerstand 1206, 4,7 kΩ, 1 %, 250 mW | Bus-Pull-ups, 1-Wire-Pull-up | 10 | 0.020 | 0.20 | Walsin, Art. 346683 |
| `WAL WR12X4703FTL` | SMD-Widerstand 1206, 470 kΩ, 1 %, 250 mW | Watchdog Rext R43 | 5 | 0.020 | 0.10 | Walsin; Alt. `VIS CRCW12 470K` |
| `YAG RC1206 200K` | SMD-Widerstand 1206, 200 kΩ, 1 %, 250 mW | Teiler (16×), R80 Rücklesen J1-10 | 20 | 0.050 | 1.00 | Yageo, Art. 445214 |
| `WAL WR12X47R0FTL` | SMD-Widerstand 1206, 47 Ω, 1 %, 250 mW | SCK/MOSI zum Display, R76 3V3 zu den Fühlern | 5 | 0.020 | 0.10 | Walsin, Art. 346682 |
| `CL31B225KBHNNNE` | MLCC 1206, 2,2 µF, 50 V, X7R (Samsung) | Watchdog-Zeit C11 | 2 | 0.200 | 0.40 | ab v2.2 (Review: 2u2 + 470k statt 10u + 100k); Alt. `12065C225KAT2A` |
| `WAL WR12X1003FTL` | SMD-Widerstand 1206, 100 kΩ, 1 %, 250 mW | Teiler (16×), Gates, Basen, RCLK, R77 Bus B, R79 Rücklesen J1-10 (23×) | 30 | 0.020 | 0.60 | Walsin, Art. 346638, begrenzte Stückzahl; Ersatz `SMD 1/4W 100K` (5 %, Art. 18243, 0,05 €) |
| `KERKO 100N` | Keramik 100 nF, RM 5 | Abblockung, C13 am Fühlerstecker | 15 | 0.040 | 0.60 |  |
| `FR-A 470U 35` | Elko radial 470 µF 35 V, Panasonic FR (EEUFR1V471), 105 °C, langlebig, low ESR, Ø10×16, RM 5 | Puffer 5 V (C1) | 2 | 0.290 | 0.58 | ab v2.2 statt RAD 470/16 (Langlebigkeit im warmen Gehäuse); Alt. `RAD KY 470/25` (Chemi-Con KY, 7000 h) |
| `CL31B106KAHNNNE` | MLCC 1206, 10 µF, 25 V, X7R (Samsung) | Puffer 3,3 V (C2) | 2 | 0.200 | 0.40 | ab v2.2 Keramik statt Elko (kein Austrocknen); Alt. `12063C106KAT2A` (AVX) |
| `MSTBVA 2-G 5,08` | Phoenix Leiterplatten-Grundleiste 2-pol., stehend, RM 5,08, 320 V 12 A, 15,9 mm hoch | X1 230-V-Eingang, steckbar (nahe Hinterkante, Stecker von oben) | 1 | 0.650 | 0.65 | ab v2.2 stehend (nichts über die Kante, mehr Sicherheit) |
| `MVSTBR 2-ST 5,08` | Phoenix Leiterplattenstecker 2-pol., Schraubanschluss, Leiter 90° zur Steckrichtung, RM 5,08, 320 V 12 A | Netzkabel an X1, Kabel flach nach hinten | 1 | 1.500 | 1.50 | Aderendhülsen; passt auf MSTBVA. Falls Kabel zur falschen Seite abgeht: `MVSTBW 2-ST 5,08` |
| `MCV 3 G 3,5` | Phoenix Leiterplatten-Grundleiste 3-pol., stehend, RM 3,5, 160 V 8 A, 12,6 mm hoch | J4/J5 1-Wire DS18B20 (Vorderkante) | 2 | 0.870 | 1.74 | 160 V reicht: nur 3,3 V |
| `FMC 3 ST 3,5` | Phoenix Leiterplattenstecker 3-pol., Push-in, RM 3,5, Leiter bis 1,5 mm² | DS18B20-Kabel (offene Enden) an J4/J5 | 2 | 2.400 | 4.80 | Adern werkzeuglos (mit Aderendhülse 0,25 mm²) |
| `CIMCO 187203` | Aderendhülsen isoliert 0,25 mm², 8 mm, hellblau, 100 Stück (Art. 187203) | feine DS18B20-Adern (AWG 28–26) für J4/J5; benötigt 10, kleinste Packung 100 | 1 | 4.500 | 4.50 | Crimpzange nötig; Ader doppelt umlegen, nicht verzinnen |
| `VT IFSH-R-6,35` | Flachsteckhülse vollisoliert 6,3 mm, rot, 0,5–1,5 mm², 300 V (VOGT, Art. 231371) | Netzkabel-Anschluss | 2 | 0.200 | 0.40 | 6,35 mm = Standard-6,3-mm-Flachstecker; billiger: `IFSH-R-6,35` (FREI, 0,15 €). 4,8 mm vollisoliert gibt es nur blau für 1,5–2,5 mm²: `VT IFSH-B-4,75` (0,18 €), rot 0,5–1,5 mm² nur unisoliert |
| `LITT 56000001009` | Sicherungshalter TR5, print | 230-V-Eingang | 1 | 0.860 | 0.86 |  |
| `LITT 37205000411` | Kleinstsicherung TR5 träge 500 mA | 230-V-Eingang | 3 | 0.510 | 1.53 | 2 Reserve |
| `EPC B72207-S 27` | Varistor SIOV-S07K275, RM 5 | 230-V-Eingang (optional) | 1 | 0.130 | 0.13 |  |
| `SL 1X36G 2,54` | Stiftleiste 1×36 gerade, RM 2,54 (Art. 19504) | JP1 Bypass (2 Pins abbrechen) | 1 | 0.300 | 0.30 | |
| `JUMPER 2,54 SW` | Kurzschlussbrücke RM 2,54 (Art. 9017) | JP1 (gesteckt = ESP darf übernehmen) | 2 | 0.020 | 0.04 | |
| `WSL 26W` | Wannenstecker 26-pol. gewinkelt, RM 2,54 (Art. 22830) | J1, J2 (Kabel nach hinten) | 2 | 0.290 | 0.58 |  |
| `HAN 526 6803` | Pfostenbuchse 26-pol. (Harting) | 2 neue Kabel: CPU-Board → J1 und J2 → X4 Platine (je 2) | 5 | 1.650 | 8.25 | 1 Reserve; Originalkabel bleibt unangetastet (Rückbau) |
| `AWG 28-26G 3M` | Flachbandkabel 26-pol., 3 m | beide 26-pol. Kabel | 1 | 4.600 | 4.60 |  |
| `BKL 10120802` | Buchsenleiste 1×36 RM 2,54, vergoldet | DevKit steckbar (2 Reihen à 22) | 3 | 1.750 | 5.25 | je Reihe auf 22 Pins kürzen, 1 Reserve |
| `WSL 14W` | Wannenstecker 14-pol. (2×7) gewinkelt, RM 2,54 (Art. 22821) | J3 Display (Kabel nach hinten) | 1 | 0.240 | 0.24 |  |
| `PFL 14` | Pfostenbuchse 14-pol. (IDC) | Kabel J3-Seite | 2 | 0.160 | 0.32 | 1 Reserve |
| `BKL 10120525` | Stiftleiste 2×20 gerade, RM 2,54 | Adapterseite: steckt in der Pi-Buchse, 14 Adern angelötet | 1 | 0.630 | 0.63 | |
| `AWG 28-14G 3M` | Flachbandkabel 14-pol., 3 m | Kabel J3 → Display-Adapter | 1 | 2.590 | 2.59 |  |

**Summe ≈ 70.91 €** (Richtwert, ohne Versand).

## Nicht in dieser Liste
- ESP32-S3-DevKit N16R8 (DevKitC-1-kompatibel), optional Display GDEY031T10-T21 + Adapter ESP32-FTS02-CV031 (Good Display).
- Platine: Gerber aus `hardware/x4_pcb/fab/` (Handlöt-Variante) bzw. `fab_pcba/` (Bestückungsvariante) bei einem Leiterplattenfertiger nach Wahl.

## PCBA-Variante: THT-Teile selbst löten
Wenn der Bestückungsservice nur SMD bestückt, werden die THT-Teile der PCBA-Platine von Hand
eingelötet: Netzteil PS1 (IRM-03-5), X1, J1–J5,
DevKit-Buchsenleisten, JP1. Kabel, Pfostenbuchsen und Aderendhülsen wie in der Liste oben.

| Reichelt-Nr. | Bezeichnung | Verwendung | Menge | Einzel € | Summe € |
|---|---|---|---:|---:|---:|
| `MW IRM-03-5` | AC/DC-Modul 5 V / 600 mA, THT | PS1 Versorgung 230 V → 5 V | 1 | 6.200 | 6.20 |
| `MSTBVA 2-G 5,08` | Grundleiste 2-pol. stehend RM 5,08, 320 V | X1 230-V-Eingang | 1 | 0.650 | 0.65 |
| `MVSTBR 2-ST 5,08` | Stecker 2-pol. Schraub, Leiter 90° | Netzkabel an X1 | 1 | 1.500 | 1.50 |
| `WSL 26W` | Wannenstecker 26-pol. gewinkelt | J1, J2 | 2 | 0.290 | 0.58 |
| `WSL 14W` | Wannenstecker 14-pol. gewinkelt | J3 Display | 1 | 0.240 | 0.24 |
| `MCV 3 G 3,5` | Grundleiste 3-pol. stehend RM 3,5 | J4/J5 DS18B20 | 2 | 0.870 | 1.74 |
| `FMC 3 ST 3,5` | Stecker 3-pol. Push-in RM 3,5 | DS18B20-Kabel | 2 | 2.400 | 4.80 |
| `BKL 10120802` | Buchsenleiste 1×36 RM 2,54, vergoldet | DevKit (2 × 22, kürzen), 1 Reserve | 3 | 1.750 | 5.25 |
| `SL 1X36G 2,54` | Stiftleiste 1×36 gerade | JP1 (2 Pins) | 1 | 0.300 | 0.30 |
| `JUMPER 2,54 SW` | Kurzschlussbrücke RM 2,54 | JP1 | 2 | 0.020 | 0.04 |

**Summe THT-Teile PCBA ≈ 21.30 €** (Richtwert). Dazu Kabel/Zubehör aus der Hauptliste: `HAN 526 6803` 5,
`AWG 28-26G 3M` 1, `PFL 14` 2, `AWG 28-14G 3M` 1, `BKL 10120525` 1, `CIMCO 187203` 1, `VT IFSH-R-6,35` 2.

Schnellerfassung PCBA (Artikelnr; Menge):
```
MW IRM-03-5;1
MSTBVA 2-G 5,08;1
MVSTBR 2-ST 5,08;1
WSL 26W;2
WSL 14W;1
MCV 3 G 3,5;2
FMC 3 ST 3,5;2
BKL 10120802;3
SL 1X36G 2,54;1
JUMPER 2,54 SW;2
HAN 526 6803;5
AWG 28-26G 3M;1
PFL 14;2
AWG 28-14G 3M;1
BKL 10120525;1
CIMCO 187203;1
VT IFSH-R-6,35;2
```

## Anmerkungen
- **LTV 847 statt PC847:** gleiche Pinbelegung (4 Kanäle, DIP-16), CTR 50–600 %. Vorwiderstand ab v2.2 1 kΩ (≈ 2 mA: CTR 50 % gilt erst bei 5 mA, Reserve für Minimal-Exemplar und LED-Alterung); Muster-Kanal prüfen. Gleichwertige Alternative: `KB 847` (FREI, No-Name, laut Reichelt „PC847 = KB847 = LTV847“, CTR ≥ 50 %, 0,48 €).
- **Langlebigkeit (ab v2.2, Platine sitzt im warmen Reglergehäuse):** C1 als 105-°C-Low-ESR-Langlebigtyp, C2/C11 als X7R-Keramik (kein Elko, der austrocknet). Elko-Lebensdauer verdoppelt sich je 10 K weniger Temperatur.
- **Sicherung TR5:** Halter LITT 560… und Sicherung LITT 372… sind dieselbe Bauform (TR5, RM 5,08).
- **Varistor:** optional, Bestückung nach Wahl.
- **X1 steckbar:** Grundleiste MSTBVA 2-G 5,08 stehend nahe der Hinterkante, Stecker MVSTBR von oben, Kabel flach nach hinten (ab v2.2: nichts ragt über die Kante). Stecker hält durch Reibung.
- **Buchsenleisten:** 1×36 je Reihe auf 22 Pins kürzen (DevKit 2 × 22, Pinbelegung DevKitC-1, geprüft 6.12.2026).
- **Display-Kabel:** Hauptplatine J3 (Wannenstecker 2×7, gewinkelt, an der Hinterkante) → 14-pol. IDC-Flachband → Adapterseite angelötet an Stiftleiste 2×20, die in der Pi-Buchse des Adapters steckt (40-pol. Kabel zu unhandlich). Prototyp: Dupont-Kabel Stecker–Buchse.

## CSV-Import bei Reichelt
`bestellliste_reichelt.csv` (alles) und `bestellliste_reichelt_pcba.csv` (nur THT-Teile zur PCBA) haben das Format eines
Reichelt-Exports: **UTF-8 mit BOM, keine Kopfzeile, Semikolon, alle Felder in Anführungszeichen,
drittes Feld leer, Zeilenende LF**, z. B. `"MW IRM-03-5";"1";""`.

## Schnellerfassung (Artikelnr; Menge)
```
MW IRM-03-5;1
IM03TS;6
LTV 847;8
74HC 595;5
74HC 123;1
GS 16;12
AO3400A;3
BC 547B;5
BAT 43 SMD;6
LL4148;40
WAL WR12X1000FTL;5
WAL WR12X1001FTL;40
WAL WR12X4701FTL;10
WAL WR12X4703FTL;5
YAG RC1206 200K;20
WAL WR12X47R0FTL;5
CL31B225KBHNNNE;2
WAL WR12X1003FTL;30
KERKO 100N;15
FR-A 470U 35;2
CL31B106KAHNNNE;2
MSTBVA 2-G 5,08;1
MVSTBR 2-ST 5,08;1
MCV 3 G 3,5;2
FMC 3 ST 3,5;2
CIMCO 187203;1
VT IFSH-R-6,35;2
LITT 56000001009;1
LITT 37205000411;3
EPC B72207-S 27;1
SL 1X36G 2,54;1
JUMPER 2,54 SW;2
WSL 26W;2
HAN 526 6803;5
AWG 28-26G 3M;1
BKL 10120802;3
WSL 14W;1
PFL 14;2
BKL 10120525;1
AWG 28-14G 3M;1
```
