# X4-Board: Merkliste für die nächste Platinenversion (v2.4)

Stand 9.12.2026. Grundlage: gefertigte PCBA **v2.3**. Diese Datei sammelt alles, was bei der nächsten
Version besser werden muss – auch Befunde aus dem Prototyp-Test (dort ergänzen). Für eine neue Version **erst diese Liste
abarbeiten**, dann die Bestell-Checkliste unten.

## 1. Befunde an v2.3 (Mängel der gefertigten Platine)

| Nr. | Befund | Folge bei v2.3 | Abhilfe v2.4 |
|---|---|---|---|
| M1 | **Keine Prüfpunkte** | Messen nur über Bauteilpads, DevKit-Lötstellen und einen zusätzlichen IDC-Stecker im Flachkabel (siehe README „Messpunkte v2.3“) | Testpads/Ösen nach Abschnitt 2, im Siebdruck beschriftet |
| M2 | **Versionsaufdruck falsch:** Unterseite zeigt „ESP32-S3 X4-Board v2.2“, Platine ist v2.3 (Text in gen_pcb.py beim Versionssprung nicht nachgezogen) | Boards von Hand mit „2.3“ kennzeichnen (Lackstift). **Erkennung v2.3: R79/R80 bestückt** (Rücklesen J1-10 -> IO48) | Aufdruck aus `BOARD_VERSION` in gen_pcb.py (seit 9.12.2026), siehe Abschnitt 3 |
| M3 | **Version nur auf der Unterseite** | Im Einbau nicht lesbar | Version + Datum zusätzlich auf der Oberseite, an einer im Einschub sichtbaren Stelle |
| M4 | **Bestückungsdruck zu klein:** 125 Texte 0,45–0,7 mm hoch, Strich 0,08–0,1 mm (übliches Fertiger-Minimum ≈ 1 mm / 0,15 mm) | Kennung/Wert vieler Bauteile kaum lesbar (maschinelle Bestückung nicht betroffen) | Alle Texte ≥ 1,0 mm / 0,15 mm; wo kein Platz: nur Kennung, Werte im Bestückungsplan (PDF) |
| M5 | Bestückungsdruck an der Platinenkante abgeschnitten (DRC-Warnung `silk_edge_clearance`: Text „J3 Display“, Umriss J3, Umriss PS1) | kosmetisch | Texte/Umrisse von der Kante weg |
| M6 | *(nice to have, kein Blocker)* Nur K5 lässt sich zurücklesen (IO48 über R79/R80); ob **K1–K4** umgeschaltet haben, sieht die Firmware nicht. **Kein Fehler, fehlende Überwachung:** alle Spulen hängen parallel an Q1, das Rücklesen von K5 beweist Spulenstrom | Unentdeckt bliebe nur ein mechanisch klemmender Kontakt von K1–K4. Nachrüstbar: Draht von **IO46** (DevKit-Leiste XL Pin 14, auf v2.3 unbelegt; Strapping-Pin, als Eingang unkritisch, weil IO0 beim Booten HIGH ist) über Teiler 100k/200k an eine CPU-seitige Spalte (COM eines Relais, z. B. K1 Pin 3 = CA0) | Rücklesen je Relais (oder Dioden-ODER der CPU-seitigen Spalten an einen Eingang); freie GPIOs: nur IO46 (IO44 = U0RXD, IO35–37 = PSRAM) |
| M7 | **USB des DevKit zeigt nach hinten** zu J2 (README „Annahmen“ 4) | Zum Flashen per Kabel ggf. J2-Kabel ziehen oder Winkelstecker (später OTA) | Lage prüfen, wenn das DevKit ohnehin verschoben wird |

Weitere Befunde aus dem Prototyp-Test **hier als M8 ff. eintragen.**

## 2. Prüfpunkte (zu M1)

| Gruppe | Netze | Hinweis |
|---|---|---|
| Masse | GND (mind. 3 Stück verteilt), davon **eine Masseöse** für die Oszi-Klemme | nicht im 230-V-Bereich |
| Versorgung | P5V, P3V3 | |
| Relais | RELP, RELN (Drain Q1), WDQ (Gate Q4), IO38 (Gate Q1 über R1) | Spulenstrom weiter über JP1 messbar |
| Watchdog / 595 | RCLK, NOE (/OE), SERBACK (QH') | |
| Bus | CBUS_A, PBUS_A, CBUS_B, PBUS_B, EBUS_A, EBUS_B | CPU-Seite / Uhrseite / Sender (NO) |
| Matrix | je eine Zeile (z. B. Z11) und eine Spalte beidseitig (CA0, PA0) | |

Ausführung: SMD-Testpads ≥ 1,5 mm oder Ösen 1 mm Bohrung, Siebdruck mit Netzname, Abstand zu Bauteilen für Prüfspitzen/Klemmen.
Keine Prüfpunkte im Primärbereich (230 V).

## 3. Versionskennzeichnung (zu M2/M3)

- Quelle ist **`BOARD_VERSION`** oben in `gen_pcb.py` (steht auf „v2.4“). Bei **jeder** Änderung an der Platine hochzählen.
- Aufdruck: Oberseite und Unterseite, mit Datum (JJJJ-MM-TT) und Variante („PCBA“ / „Hand“).
- Fertigungsdaten (`fab*/`) und Commit-Nachricht nennen dieselbe Version; Git-Tag `x4board-v2.4` bei der Bestellung.

## 4. Bestell-Checkliste (vor jeder Bestellung abhaken)

1. Merkliste Abschnitt 1 abgearbeitet oder bewusst verschoben (mit Begründung hier vermerkt).
2. `BOARD_VERSION` hochgezählt; Aufdruck in der Vorschau (`fab*/render_beschriftung.png`) auf **beiden Seiten** geprüft.
3. Beide Varianten neu erzeugt: DRC 0 Fehler / 0 offen, `check_nets.py` „Netzliste OK“; Warnungen durchgesehen
   (Siebdruck-Warnungen nicht pauschal ignorieren: Textgröße, Kante).
4. Gerber-ZIP, BOM, CPL aus **demselben** Lauf (Zeitstempel/Commit); BOM- und CPL-Bauteile deckungsgleich.
5. Vorschau des Bestückungsservice: Lage/Polarität aller gepolten Teile (Dioden, C1, Q1–Q4, ICs, Relais Pin 1 = Spule +), Teileverfügbarkeit.
6. Prüfpunkte vorhanden und beschriftet.
7. Doku nachgezogen (README, esp32_x3_schaltplan.md, NOTES.md), Commit + Tag, erst dann bestellen.
