# Trimatik-MC/B Bus (Stecker 58) – Befunde

> **Ordner umgezogen (9.12.2026).** Pfade in älteren Einträgen gelten sinngemäß: Oszi-Skripte (`hantek.py`, `ab_cap.py`,
> `x4scope/*.py` …) -> `oszi/`; `bus_sniff/`, `bus_emu/`, `panel_scan/`, `ds18b20_check/` -> `uno/`; `ab/`, `x4scope/`
> -> `messungen/`; Stecker-58-Daten (`tel_*`, `watch_*`, `bus1_*`, `calib_*`, Screenshots) -> `messungen/stecker58/`;
> `X3_matrix.md`, `X4_messtabelle.md` -> `messungen/`; `esp32_x3_schaltplan.md`, `schaltplan_v*.html` -> `hardware/schaltplan/`;
> Bestellliste -> `hardware/bestellliste/`; `backup/` -> `doku/archiv/`.

## Oszi (Voltcraft DSO-3062C = Hantek DSO5062B)
- Kein SCPI; Hantek-Bulk-Protokoll, Client hantek.py.
- **Settings-Write (0x11) ändert HORIZ-TB nur in der Anzeige, nicht die Erfassung!** Zeitbasis
  nur per Tasten (0x28/0x29) setzen. Trigger-Modus ebenfalls per Taste (Trigger-Menü 0x2A, dann F4 = 0x04).
  Ob Trigger-Pegel/Holdoff per Write greifen: unklar.
- Nach Aus/Ein steht TRIG-MODE wieder auf 0 (Auto) -> press(0x2A), press(0x04) => 1 (Normal), danach press(0x00) = Menü schließen (offenes Menü verdeckt rechten Rand -> wait_new erkennt nichts). Vor jedem Logger prüfen!
- Samples: im Normal-Modus beim Warten sub=0x03 -> Screenshots auswerten (scr.py, decode.py).
- Screenshot 800x480 8-bit-Palette; CH1-Farbindex 35, CH2 250; Gitter 40 px/div horizontal (19,2 div), 50 px/div vertikal.

## Bus (ohne Fernbedienung, Regler sendet)
- Nur die „18 V“-Leitung bewegt sich: idle ≈20,8 V, aktiv ≈10,4 V (unbelastet). Andere Leitung ≈13,1 V konstant.
- Telegramm: Präambel 39 ms Low, dann 18 Bits PWM, Periode 8,0 ms:
  kurz = 2,5 ms High (Bit 0), lang = 6,5 ms High (Bit 1), Rest der Periode Low. Danach idle High.
- Abstand ca. 8–26 s (früher 23,7 s gemessen, mit anderer Methode).
- Beobachtete Telegramme (4.12.2026, 12:08–12:11):
  A 1001 1001 0000 0000 01
  B 0000 1001 0000 0000 01
  C 1000 1001 0000 0000 11
  Alle mit ungerader Anzahl Einsen.

## Zyklus (4.12.2026, 12:19–12:33, Dummy, Schema A)
- Fester Ring A -> B -> C, Abstand ≈ 23,5 s (jeder Typ alle ≈ 70 s). Dubletten im Log = Logger-Artefakt.
- Programmwahlschalter C in allen 6 Stellungen: Telegramme bitgleich -> Betriebsart steht NICHT im Reglertelegramm.
- Vermutung: Abfragen an die FB; Bits 9–16 = Antwortfelder (ohne FB leer).

## Lasttest 1 kΩ zwischen den Busleitungen (12:39)
| | CH1 | CH2 |
|---|---|---|
| ohne Last Ruhe | 21,0 | 13,1 |
| 1k Ruhe | 20,9 | 18,3 (2,6 mA) |
| ohne Last Präambel | 10,7 | 13,1 |
| 1k Präambel | 10,6 | 11,1 (0,5 mA rückwärts) |
- CH1 hart getrieben (Sendeleitung Regler). CH2 weich, ≈2 kΩ nach ≈13 V (rückwärts ≈4 kΩ, nichtlinear)
  -> Strommessung/Empfang der FB-Antwort über CH2 wahrscheinlich.
- Bus liefert nur wenige mA -> ESP32 braucht eigene Versorgung + galvanische Trennung.
- Statische Last ändert Telegramme nicht.
- Betriebsanleitung Trimatik-MC/B (Scan, 28 S.): doku/Trimatik-MCB_Betriebsanleitung_5581081.pdf

## Hypothese FB-F (4.12.2026)
- FB-F kann Außentemperatur und Warmwassertemperatur anzeigen (Anleitung Pos. 3 + 5?), NICHT Kesseltemperatur.
  -> Regler muss diese Messwerte senden; A/B/C evtl. keine reinen Abfragen, sondern Messwert-Telegramme.
- Fühlereingänge hängen an Festwiderständen (Dummies) -> konstante Messwerte erklären bitgleiche Telegramme.
- Nächster Test: je Fühler (Außen, WW, Kessel als Gegenprobe) Widerstand ändern, je Stufe ≥ 2 Ringe (≈2,5 min),
  Uhrzeit notieren; vergleichen, welcher Typ/welche Bits reagieren.

## Anleitung S. 15 „Sensortemperaturen abfragen“ (Taste ? + Drehknopf an der Schaltuhr)
| Kennziffer | Sensor |
|---|---|
| 1 | ATS Außentemperatur (Wert gedämpft: „berücksichtigt Wind, Sonne, Wandtemperatur“) |
| 2 | VTS Vorlauf, nur Mischerkreis (Schema B/C) |
| 3 | KTS Kessel |
| 5 | STS Speicher (Warmwasser) |
| 7 | RTS Raum, nur mit digitaler FB im RS-Betrieb |
-> FB-F zeigt Außen + WW = Kennziffer 1 + 5 (nicht 3 = Kessel).

## Anleitung S. 9 „Heizungsanlage mit Fernbedienung-F“, Schema A
- Programmwahlschalter am Regler muss auf „C“ (Fernbedienung) stehen.
- Betriebsprogramm, Zeitprogramm und Raumtemperatur werden AN DER FB-F eingestellt.
  -> FB-F -> Regler vermutlich: Betriebsprogramm, Tag/Nacht-Status bzw. Schaltzeit, Raumsollwert.
  -> Regler -> FB-F vermutlich: Außen- und Speichertemperatur (Anzeige).

## Test Speicherfühler (4.12.2026, 13:24–13:28, Log tel_log3.txt)
- STS per Widerstand auf 95 °C (Kennziffer 5 zeigt 95 °C), 12 Telegramme = 4 Ringe.
- Ergebnis: A/B/C bitgleich wie vorher, Bits 9–16 weiterhin 0.
  -> Speichertemperatur steht ohne FB NICHT im Reglertelegramm.
  -> Vermutung: Regler liefert Messwerte nur auf Anforderung der FB (Antwortfelder / weitere Telegrammtypen erst mit FB).

## Forum Viessmann-Community, Thread 321028 (gelesen 4.12.2026)
Kopie + Bilder: doku/forum/ (forum_321028.pdf, .txt, chris_*.png, christian77_sequenzen.png)
- Christian-77 (03/2023): gleiche Messung ohne FB wie wir: 39,5 ms Low, 18 Symbole à 8 ms, alle 23,7 s,
  exakt unsere Sequenzen B, C, A. -> unsere Befunde bestätigt, gleiche Firmware.
- Trimatik-Chris (12/2025) hat eine **Fernbedienung-MC** (nicht -F!) analysiert:
  - Pegel 18/10 V, Kodierung wie oben (PWM 8 ms).
  - **Halbduplex auf derselben Leitung**: Oszi (chris_oszi_rx_tx.png) zeigt Regler-Telegramm,
    dann sendet die FB selbst (eigene Low-Präambel + PWM-Bits), dann antwortet der Regler.
  - Zyklus (chris_zyklus.png): Regler „Puls 1“, 24 s, „Puls 2“, 24 s, „Kommunikation“ -> alle 70 s
    = unser Ring A->B->C; nur bei einem der drei antwortet die FB. Zusätzlich sendet die FB
    einen „700 ms Puls alle 50 s“ (Zweck unklar; evtl. Anmeldung/Lebenszeichen).
  - FB-Telegramm (chris_bitzuordnung.png): „2*8 Bit + Parity“; gezeigt je 8 Bit + Paritätsbit:
    `0011 0010 1` = Wahlschalter Rot/Blau, `0110 1110 1` = Drehknöpfe Tag/Nacht (Temperaturen).
    Wahlschalter-Tabelle: 0001 0000 1 Frost-Frost | 0011 0100 1 Sonne-Frost | 0011 0010 1 Sonne-Mond |
    0011 0110 0 Sonne-Sonne | 0001 0001 0 Mond-Mond. Alle Beispiele haben **gerade Parität**.
  - Regler-Daten enthalten Außen- und WW-Temperatur (sonst nichts gefunden) -> passt zu unserer
    Vermutung: Messwerte kommen erst, wenn eine FB antwortet.
  - FB-Eingangsschaltung (chris_fb_eingangsschaltung.png): Brückengleichrichter (polungsfrei), 78L05,
    Goldcap 0,47 F. Senden: BC337 (Q2) zieht den Bus über 12-V-Z-Diode (D3) auf ≈ 12 V -> „10 V“-Pegel.
    Empfang: 12-V-Z-Diode D6 + BC338 (Q3) erkennen Bus > 12 V.
    -> **Low entsteht durch Klemmen, nicht durch Kurzschluss**; ESP-Sender kann das genauso nachbilden.
- **Paritätsprüfung unserer Telegramme**: 9+9-Aufteilung (8+P je Byte) passt NICHT (A/B/C).
  16 Datenbits + gerade Parität (Bit 17) + Bit 18 = 1 (Stoppbit?) passt für A, B, C.
  -> Arbeitshypothese Rahmen: Präambel | 16 Datenbits | P (gerade) | 1.
- Christian-77: ESP32-Logger „TrimatikLogger“ (GitHub) liest NICHT Stecker 58, sondern den internen
  5-V-A/B-Kanal Schaltuhr 9519249 <-> Regelbox 7408217 (Lötaugen rechts neben DIP S1; ältere Box 7403690:
  S104 bzw. laut Trimatik-Chris dort keine digitalen Signale). Liefert mehr Werte als Stecker 58.
  5 V von LM7805 (X4 auf Hauptplatine 7405625) bzw. 12 V an der Schaltuhr bei überbrücktem R402.
- Offen: Ist das Protokoll der FB-F identisch mit dem der FB-MC? Welches unserer Telegramme ist die
  „Kommunikation“? Nächster Schritt: FB-Antwort nachbilden (Bus über Z-Diode auf ≈ 10–12 V klemmen)
  im Zeitfenster nach dem Regler-Telegramm.

## GitHub cenders77/TrimatikLogger (Christian-77; gelesen 4.12.2026, README in doku/forum/TrimatikLogger_README.md)
- Betrifft den internen A/B-Kanal (Regelbox <-> Schaltuhr, Kontakte 3=A, 6=B), NICHT Stecker 58.
  1200 Bd 8E1, 5-V-Pegel, Austausch alle ≈1,695 s, 15 Bytes = 5 Elemente à 3 Byte
  (0F xx = Abfrage an Schaltuhr, 1F xx yy = Wert der Regelbox, 3F = Störung).
  Werte: 1F 31 = Außen ×4 (signed), 32 = Vorlauf ×2, 33 = Kessel ×2, 35 = WW ×2, 25 = Relais-Bits, 3A = Anzeige.
- **Wichtig für uns:** „nach 13 Telegrammen wird der Break auf ein Telegrammintervall (1,72 s) verlängert und
  währenddessen auf dem Zweidrahtbus (Stecker 58) eine Nachricht gesendet“ -> 14 × 1,695 s ≈ 23,7 s
  = unser Telegrammabstand. Der Regelbox-µC bedient Stecker 58 also im Zeitmultiplex zum A/B-Kanal.
  -> Das Antwortfenster der FB liegt wahrscheinlich innerhalb dieser ≈1,7 s.
- README: Trimatik-MC/B 7450365-B sei „anders aufgebaut“, Zugang über Stecker 58/24+25; Verweis auf
  mikrocontroller.net/topic/543681 (Olli Z., Comfortrol 7450180 am 2-Draht-Bus). Unsere Telegramme sind
  aber bitgleich mit Christian-77s Trimatik-MC -> Stecker-58-Protokoll offenbar gleich.
- Alternative Datenquelle, falls Stecker 58 zu wenig liefert: A/B-Kanal anzapfen (falls unsere Regelbox ihn hat).

## mikrocontroller.net/topic/543681 (Olli Z. u. a., 2022–2026; gelesen 4.12.2026)
- Betrifft Eurola OC / VR18 + LGM18, Condensola, Comfortrol 7450180 – KEINE Trimatik, keine Klemmen 24/25.
- Dortiger „2-Draht-Bus“ (Stecker 58B/141/142): 18 V Ruhepegel, aber **UART 1200 Bd 8E1** (Bitzeit 0,85 ms),
  Nachrichten „02 xx“ (2 Byte) und „12 <Param> <Wert>“ (3 Byte), Temperaturen ×2 (LSB = 0,5 °C),
  z. B. 12 25 = Außen, 12 35 = Kessel, 12 45 = Speicher. Modul mit 75176 (RS485) + 80C52.
- Das ist dieselbe Protokollfamilie wie der interne A/B-Kanal der Trimatik (TrimatikLogger: 1200 8E1,
  0F/1F-Elemente, ×2-Kodierung), aber **nicht** unser Stecker 58 (PWM, 8 ms/Bit, 18 Bit).
  -> Für Stecker 58 bringt der Thread nichts direkt; höchstens Hinweis auf die Wertkodierung (×2 / ×4).

## Schaltuhr der Anlage (4.12.2026): 6 Kontakte, Beschriftung
| Kontakt | Bedeutung |
|---|---|
| 1 | 7 V AC |
| 2 | SEL 4/2 |
| 3 | A – NPN-Symbol, Emitter an GND, Ice ≤ 30 mA (Open Collector) |
| 4 | 7 V AC |
| 5 | GND |
| 6 | B – NPN-Symbol, Emitter an GND, Ice ≤ 30 mA (Open Collector) |
- A = 3, B = 6 genau wie im TrimatikLogger -> unsere MC/B hat den internen A/B-Kanal offenbar auch.
- Open Collector -> Pull-ups auf der Regelbox-Seite (laut TrimatikLogger 5-V-Pegel); passives Mitlesen möglich.
- Nächster Test: A/B gegen Kontakt 5 messen (Schaltuhr gesteckt): Erwartung 5 V Ruhe, 1200 Bd 8E1,
  alle ≈1,7 s 22-ms-Break, jeder 14. Break ≈1,7 s lang = gleichzeitig Telegramm auf Stecker 58.
- 4.12.2026: Schaltuhr steckt mit Messerkontakten in einer Platine. Diese bekommt per Flachkabel alle
  Bedienelemente (Programmwahl, Temperaturknöpfe usw.), hat Buchsen X1 und X4; X4 geht per Flachkabel weiter
  zur Platine mit dem µC (Intel 80C52), die ich „Hauptplatine“ nenne.
  Korrektur: die Schaltuhr-Platine ist NICHT die µC-Platine.
  Abgleich mit TrimatikLogger-Begriffen (Vermutung): Schaltuhr-Platine mit X1/X4 = dort „Hauptplatine 7405625“
  (5 V an X4), 80C52-Platine = dort „Regelbox“ (7408217, DIP S1, A/B-Lötaugen). Typnummern noch prüfen.
  -> Alles (Bedienelemente, Schaltuhr-A/B) läuft über das X4-Flachkabel zum 80C52.
- Leiterbahnen der Bedienelemente laufen an den Schaltuhr-Kontakten vorbei direkt zum Pfostenstecker X4.
  Die Schaltuhr bekommt nur ihre 6 Kontakte (7 V AC ×2, SEL 4/2, A, B, GND), sieht also keine Schalterstellungen.
  -> Schalterstellungen nur am X4-Flachkabel abgreifbar; über A/B kommen nur die Werte, die der 80C52 sendet
     (laut TrimatikLogger: Temperaturen, Relais, Status, Uhr-Abfragen; keine Schalterstellungen dokumentiert).

## Schaltuhr-Platine 7458366
- Aufdruck: VIESSMANN 7458366, HND 37/94, VI7407130, Layer 7458366-2 SS1A/F01A/SM1A/F02A.
- Rein passive Verbindungsplatine: nur 2 Dioden (V1, V2) an X2, sonst keine Bauteile.
- Stecker: X1 = 6-polige weiße Buchse (Schaltuhr-Messerkontakte, je 2 Lötpins -> 12 Pads),
  X3 = langer Pfostenstecker (Flachkabel von den Bedienelementen, 16 Pins;
  auf dem Foto fälschlich als „X7“ gelesen). Platine hat nur X1–X4,
  X2 = 3-polige Schraubklemme: Hauptschalter Umwälzpumpen Heizkreis A/B (für uns unwichtig; V1/V2 davor), X4 = 26-poliger Wannenstecker (2×13) zum 80C52.
- Rückseite: alle Leitungen von X3 und X1 laufen direkt auf X4 -> **X4 führt alles** (Schalter, Schaltuhr A/B,
  7 V AC, GND, X2). Abgriff per IDC-Zwischenstecker (26-pol.) ohne Löten möglich.
- Messtabelle für X4 angelegt: X4_messtabelle.md (Schritt 1 Durchgang, 2 Ruhepegel, 3 Bedienelemente).
- 4.12.2026: Schalterkodierung an X3/X4 ließ sich nicht ermitteln (Details der Messung offen).
  Vermutung: Bedienelemente werden vom 80C52 gemultiplext/als Matrix abgefragt -> nur mit Oszi sichtbar.
  Plan: Schalter zurückstellen, erst A/B (Schaltuhr-Kontakte 3/6/5) mitlesen.
- X3 hat keinen GND-Pin -> stützt Matrix-Abfrage (Zeilen/Spalten vom µC getrieben). Drehknöpfe dann eher Stufenschalter in der Matrix oder Potis mit Bezug über einen µC-Ausgang.
- Alle Bedienelemente sind Stufenschalter (keine Potis). Messvorlage Matrix: X3_matrix.md.
- 6 Stufenschalter à 16 Stellungen -> vermutlich 4-Bit-Kodierschalter, Matrix 6 gemeinsame + 4 Bit-Pins = 10 von 16 X3-Pins. X3_matrix.md darauf umgestellt.
- Auf der Bedienplatine zusätzlich 2 LEDs -> belegen vermutlich 2–4 der 6 restlichen X3-Pins. LED-Abschnitt in X3_matrix.md.
- LEDs: grün = Absenk-/Abschaltbetrieb, rot = Warmwasseraufbereitung (vom 80C52 über X3 geschaltet -> am Flachkabel mitlesbar; ob auch auf A/B enthalten, offen).
- Schalter drehen endlos (kein Anschlag) -> Messung ab frei gewählter Startstellung, 16 Rasten in einer Richtung (X3_matrix.md angepasst).
- 4.12.2026: Abgriff an A/B bzw. X1/X3 ohne Löten nicht möglich; Löten soll vermieden werden. Lötfreie Optionen: Stecker 58 (Schraubklemmen), 26-pol. IDC-Zwischenstecker/Abzweig auf X4-Flachkabel (Kaufteil), Messnadeln durch die Flachkabel-Isolierung.
- Vorlauffühler nicht vorhanden. 4.12.2026: zusätzlicher Pfostenstecker auf X4-Flachkabel, Oszi CH1 = A, CH2 = B.

## A/B-Kanal gemessen (4.12.2026, ab_cap.py, Rohdaten ab/run1, ab/run2)
Aufbau: zusätzlicher Pfostenstecker auf X4-Flachkabel, CH1 = A, CH2 = B, 5 V/div (Tastkopf 10x).
Ruhepegel A und B ≈ 6,5 V, Low ≈ 1 V. Trigger CH2 fallend, VPOS -17 (≈3,4 V), Normal, 4 ms/div (TB 19).
**HORIZ-TRIGTIME per Settings-Write funktioniert (Einheit ps)** -> Telegramm abschnittsweise aufnehmbar.
Screenshot: 10 px/ms bei 4 ms/div, 1 Bit (1200 Bd) ≈ 8,3 px -> sauber dekodierbar.

**Protokoll = TrimatikLogger (1200 Bd 8E1), auch an unserer MC/B bestätigt.** Ein Telegramm (Zeit ab Trigger):
| t [ms] | B (Regelbox) | A (Schaltuhr) | Bedeutung |
|---|---|---|---|
| 0 | Break ≈ 33 ms | | |
| 34 | 0F 7F | 80 | Abfrage Datumswechsel (README: 84 bzw. A4; bei uns 80) |
| 79 | 0F 45 | FF? | Abfrage aktive Schaltuhrkanäle (Antwort unsicher) |
| 122 | 1F 2F 00 | | Status fehlerfrei |
| 165 | 1F 3A 00 | | Anzeigewert (Kessel ×2) = 0 |
| 209 | 1F xx yy | | wechselnder Parameter |
Beobachtete Wechselparameter:
- 1F 31 64 -> Außen = 0x64/4 = 25,0 °C (Dummy-Widerstand)
- 1F 32 FF -> Vorlauf: kein Fühler (passt)
- 1F 34 FF -> unbekannt (wie README)
- 1F 35 38 -> Speicher = 0x38/2 = 28,0 °C
- 1F 37 FF -> NEU, nicht im README
- 1F 25 91 -> Relais 80 HK B + 10 Mischer zu + 01 Brenner
- 1F 26 CB -> README: immer 13; bei uns CB
- 1F 33 (Kessel) in dieser Stichprobe nicht erwischt.
Offen: Werte gegen Anzeige der Schaltuhr prüfen (Taste ? Kennziffer 1/3/5), Antwort auf 0F 45, Bedeutung 26/37.
- Abgleich Schaltuhr-Anzeige (Taste ?, 4.12.2026): Kennziffer 1 = 25 °C, 3 = 0 °C, 4 = 28 °C, 5 = 28 °C.
  -> 1F 31 64 (/4 = 25) ✓, 1F 3A 00 (Kessel 0) ✓, 1F 35 38 (/2 = 28) ✓. Umrechnung TrimatikLogger bestätigt.
  Kennziffer 4 (28 °C) nicht in Anleitung S. 15; evtl. 1F 34? (war FF) – offen.
- VTS-Test (4.12.2026): Widerstand an Stecker 2 -> Kennziffer 2 im Display leer. Der Vorlauffühler ist bei Schema A (ohne Mischer) nicht kodierbar -> 1F 32 FF erwartet.
- run3 (mit Widerstand an Stecker 2): 1F 32 FF bleibt (bestätigt). Vollständiger Wechselzyklus bisher:
  25 (Relais 91), 26 (CB), 31 (Außen 63/64 = 24,75/25,0 °C), 32 (FF), 33 (Kessel 00), 34 (FF), 35 (WW 38),
  36 (FF, neu), 37 (FF, neu). Antwort A auf 0F 45 weiterhin nicht erfasst.
- Relais 1F 25 91 (Brenner + HK B an) plausibel: Kessel-Dummy = 0 °C, Frostschutz aktiv. Gegenprobe: Kessel-Dummy auf warm -> Brennerbit 01 muss fallen.
- run4 (Kessel-Dummy 95 °C): 1F 33 BE und 1F 3A BE (190/2 = 95 °C) ✓; Relais 1F 25 90 statt 91 -> **Bit 01 = Brenner bestätigt**.
  HK-B-Pumpe (80) bleibt an. (Decoder-Artefakt „FD“ bei 192,7 ms = angeschnittenes Byte, ignorieren.)

## Entscheidungen Hardware ESP32 (4.12.2026)
- Versorgung extern (USB-Netzteil), NICHT aus den 7 V AC der Schaltuhr (Belastbarkeit der Wicklung unbekannt).
- Gemeinsame Masse: eine Leitung ESP-GND <-> X1 Kontakt 5 (GND). Unkritisch: Oszi-Masse (geerdet) hing schon daran.
- Reihenwiderstände in allen Signalleitungen (A/B 1–10 kΩ, X3 100 k–1 MΩ zum Mitlesen).
- Später ggf. galvanische Trennung: Optokoppler (PC817) für A/B, Digital-Isolator für 4066-Steuerung.
- Schalter-Emulation: 74HCT4066 parallel zu den Kontakten, Knöpfe auf „alle offen“, Pull-downs an Steuereingängen,
  4066 aus Trimatik-Logikversorgung (Pegel an X3 vorher messen).
- Schaltplan-Entwurf ESP32 + 3× 74HCT595 + 6× 74HCT4066 für X3: esp32_x3_schaltplan.md (Platzhalter C1..C6/D0..D3, +5V_T, Dioden – erst nach Stufe 1 festlegen).
- run5: Schaltuhr-Antwort auf 0F 45 = FF (Paritäts-/Startbit sichtbar; Decoder-Pegelerkennung korrigiert). Laut README Bits 11 TagHK1, 22 TagHK2, 44 WW, 88 Zirk -> FF = alles aktiv? Gegenprobe mit Umschalten an der Schaltuhr offen.
- run6 (Programmwahl = Brauchwasserbetrieb, Schaltuhr WW ein): Antwort A auf 0F 45 weiter FF. Relais 1F 25 9D = 80 HKB + 10 Mischer zu + 08 Zirk + 04 WW-Pumpe + 01 Brenner -> WW-Bereitung sichtbar (Brenner an, Speicher 28 °C). Kanal-AUS-Gegenprobe für 0F 45 offen.
- run7 (Schaltuhr: Mischerkreis + Zirkulation AUS): **Antwort auf 0F 45 = 55** (vorher FF).
  55 = 11 (Tag HK1) + 44 (WW); 22 (HK2/Mischer) und 88 (Zirk.) weg -> **Kanalbits wie README bestätigt**
  (je Kanal 2 Bits, oberes und unteres Nibble gleich). Relais 1F 25 95: Zirk-Bit 08 aus ✓.
  -> Schaltuhr-Emulation: ESP antwortet auf 0F 45 mit gewünschten Kanalbits, auf 0F 7F mit 80.

## X3-Pin gemessen (4.12.2026, ab/x3_*.png; CH2 an einem X3-Pin, CH1 = A)
- Pegel: high ≈ 6,3 V, low ≈ 1,5 V (nicht 0 V!) – also KEINE 5-V-Logik.
- Sehr langsam: Low-Phasen ≈ 240 ms und ≈ 440 ms, High ≈ 100 ms; zeitlich im Raster des A/B-Telegramms (1,7 s).
  -> Matrix-Abtastung im 100-ms-Bereich, völlig unkritisch fürs Timing (Software-Emulation wäre möglich).
- Folgen für Schaltplan:
  * 74HCT4066 (max 5,5 V) ungeeignet, Signal 6,3 V > VDD. -> PhotoMOS-Relais statt 4066
    (galvanisch getrennt, keine +5V_T nötig, beliebige Polarität).
  * ESP-Eingänge: 1,5 V Low liegt über VIL (0,8 V) -> Spannungsteiler 100k/100k (6,3 -> 3,15 V; 1,5 -> 0,75 V).
- Schaltplan überarbeitet (esp32_x3_schaltplan.md): PhotoMOS AQW212 statt 74HCT4066, 595 an 3V3, Teiler 100k/100k an X3-Eingängen; GPIO 26/27 frei für A-Senden.
- Schaltplan: PC847-Optokoppler statt PhotoMOS (günstiger). Richtung (welche X3-Seite wird aktiv gezogen) in Stufe 1 klären.

## ZUSAMMENFASSUNG Stand 4.12.2026
**Erreicht**
- Stecker 58 (FB-Bus): PWM-Telegramme A/B/C bekannt; Rahmen-Hypothese 16 Bit + gerade Parität + 1.
  FB antwortet halbduplex (Forum, Trimatik-Chris). Nicht weiter verfolgt, da A/B ergiebiger.
- **A/B-Kanal (Regelbox <-> Schaltuhr) vollständig dekodiert** über Abzweig-Pfostenstecker am X4-Flachkabel
  (kein Löten). 1200 Bd 8E1, Pegel ≈ 6,5 V / ≈ 1 V. Werkzeug: ab_cap.py (Screenshot-Decoder).
  - Messwerte: 1F 31 Außen /4, 1F 33 Kessel /2, 1F 35 Speicher /2, 1F 3A Anzeige /2 – gegen Display geprüft.
  - 1F 32 Vorlauf = FF (Schema A, nicht kodierbar). 1F 34/36/37 = FF, 1F 26 = CB: Bedeutung offen.
  - Relais 1F 25: 80 HK B, 10 Mischer zu, 08 Zirk., 04 WW-Pumpe, 01 Brenner (01/04/08 per Test bestätigt).
  - Schaltuhr-Antworten: 0F 7F -> 80; 0F 45 -> Kanalbits 11 Tag HK1, 22 Tag HK2, 44 WW, 88 Zirk. (FF/55 beobachtet).
- Platine 7458366 (Schaltuhr-Steckplatz) ist passiv: X1 Schaltuhr, X2 Pumpen-Hauptschalter, X3 Bedienelemente
  (16-pol.), X4 26-pol. zum 80C52 – X4 führt alles.
- Bedienelemente: 6 Drehschalter je 16 Stellungen (endlos, kodiert), 2 LEDs (grün Absenk/Abschalt, rot WW).
  X3 ohne GND -> Matrix. Ein X3-Pin gemessen: 6,3 V / 1,5 V, Phasen 100–440 ms.

**Entscheidungen**
- ESP32 extern per USB-Netzteil, gemeinsame Masse über eine Leitung (X1 Kontakt 5). Löten möglichst vermeiden.
- Schaltplan-Entwurf: esp32_x3_schaltplan.md (Stufe 1 Mitlesen, Stufe 2 Emulation mit PC847-Optokopplern).
  Schalter-Emulation: noch offen (Aufwand).

**Nächste Schritte (Plan)**
1. ESP32-Logger nur Mitlesen A/B (TrimatikLogger als Basis, Teiler 10k/10k an GPIO21/22).
2. Schaltuhr-Emulation (Antwort auf A: 0F 7F -> 80, 0F 45 -> Kanalbits) = Steuern von Tag/Nacht, WW, Zirk.
   Braucht Auftrennen der A-Ader (Zwischenkabel) oder Schaltuhr ziehen; Antwort ≈ 0,25 ms nach Stoppbit.
3. Optional: X3-Matrix mitlesen (Pinrollen C1..C6/D0..D3, Dioden, Richtung), danach über Emulation entscheiden.

**Aktueller Zustand Hardware**: Kessel-Dummy 95 °C, Widerstand an Stecker 2 (kann raus), Oszi CH1 = A,
CH2 = ein X3-Pin; Oszi-Trigger CH2 fallend, VPOS -17, Normal, TB 23 (80 ms/div), HORIZ-TRIGTIME 0.

## Entscheidung (4.12.2026): ganzes Bedienfeld nachbilden
- Ziel: Schaltuhr, beide LEDs und alle 6 Drehschalter durch den ESP ersetzen bzw. übersteuern.
- Stecker 58 / FB-Emulation entfällt (keine FB-F vorhanden).
- Gemeinsame Masse hilft bei den Schaltern nicht, weil die Knöpfe keine Masse nutzen.
  Hinweis: Die X3-Pegel (6,3 / 1,5 V) wurden gegen Trimatik-GND gemessen; GND dient also als Bezug
  fürs Mitlesen. Fürs Schalten sind nur potentialfreie Kontakte (Optokoppler) gleichwertig zum Knopf.
- Architektur-Entwurf: Bedienfeld vom X3 der Platine 7458366 abziehen; der ESP steckt per 16-pol.
  IDC-Kabel auf X3; das Original-Bedienfeld hängt nur noch am ESP (ESP tastet es selbst mit 3,3 V ab).
  Knöpfe: 24 Optokoppler-Koppelpunkte (statisch) oder 4 Optokoppler + 6 Dioden (im Abtasttakt).
  LEDs: Optokoppler-LED statt Panel-LED. Schaltuhr ziehen, A senden, B lesen.
- Nächster Messschritt: Panel abgezogen, jeden X3-Pin der Platine gegen GND mit dem Oszi messen
  (getaktet = Treiber, statisch hoch = Eingang mit Pull-up), dazu SEL 4/2 mit und ohne Schaltuhr messen.
- Board-Kandidat (4.12.2026, verworfen): ideaspark ESP32 (klassisch, WROOM) mit 1,9"-TFT (ST7789, 170x320).
  LCD fest: MOSI 23, SCLK 18, CS 15, DC 2, RST 4, BLK 32. Belegungsentwurf: 3x 595 am selben SPI (nur RCLK 25 +
  /OE 26 extra), MCP23017 an I2C 21/22 für Panel (6 Schalter- + 4 Bit-Leitungen) + LEDs + SEL, UART2 TX17 -> A, RX16 <- B.
  Frei bleiben 13, 14, 19, 27, 33 + Eingänge 34/35/36/39 (z. B. Drehgeber, braucht externe Pull-ups).
- Board-Kandidat 2 (4.12.2026): ESP32-S3-DevKitC-1-Klon N16R8 (2x USB-C, RGB-LED, 5Vin-Pin), Display separat.
  Nicht nutzbar: 35/36/37 (Octal-PSRAM), 19/20 (USB nativ), 43/44 (UART0), Strapping 0/3/45/46, 48 (RGB-LED; v1.1: 38).
  Sauber frei: 1,2,4-18,21,38-42,47 = 24. Belegungsentwurf: SPI-Display 9-12+14, 595 an demselben SPI (RCLK 8, /OE 18 mit Pull-up),
  UART1 TX17->A / RX16<-B, Panel-Schalterleitungen 4,5,6,7,15,13, Bit-Leitungen 1,2,42,41 (interne Pull-ups),
  LED-Eingänge 40,39, Panel-LEDs 38,47 (oder über 4. 595), SEL 21. Kein MCP23017 nötig.
- Entscheidung (4.12.2026): 4× 74HC595 (U5 für Panel-LEDs), Belegung siehe esp32_x3_schaltplan.md (v3, Bedienfeld-Ersatz).
  Abweichend vom Kandidat-2-Entwurf: Panel-LEDs über U5, 38/47 frei. TX17 invertiert für A.

## Schritt 1: Schalterkodierung per Arduino-Uno-Scanner (4.12.2026)
- Schaltplan v3 als HTML: hardware/schaltplan/schaltplan_v3.html. Eagle-Export nicht vorgesehen.
- Zuerst Kodierung der Schalter klären. Sketch panel_scan/panel_scan.ino (Uno, 115200 Bd):
  Panel-Pin 1-11 -> D2-D12, 12-16 -> A0-A4. Ein Pin LOW, Rest Pull-up; Ausgabe bei Änderung (400 ms stabil):
  "a-b" Kontakt, "a>b" Diode/LED (Anode a). Textzeilen im Monitor -> "# ..." als Markierung.
- Log am PC ohne pyserial: stty -F /dev/ttyACM0 115200 raw -echo; cat /dev/ttyACM0 | tee panel_scan/log.txt

## Schritt 1, Fortsetzung (5.12.2026)
- Verdrahtung tatsächlich: Panel-Pin 1-12 -> D2-D13, 13-16 -> A0-A3 (Uno-Clone CH340, /dev/ttyUSB0). Sketch v2 angepasst,
  per arduino-cli (Core arduino:avr) geflasht. Log: panel_scan/log.txt (cat|tee im Hintergrund).
- Neu: Ruhetest beim Start (D13/Board-LED stört nicht) und Haltebefehl "L a k" (Anode a Pull-up, Kathode k LOW) zum LED-Finden.
- Erster Zustand: 5>1 10>1 16>1 5>2 16>2 5>3 16>3 10>4 7>6 8>6 9>6 10>12 11>13 -- alles einseitig (Dioden/LEDs).
  LEDs (grün+rot) leiten bei ~85 uA mit ~1,7-2 V und erscheinen ebenfalls als "a>b": Kandidaten = Paare, die sich beim Drehen nie ändern.
- Skalen laut Anleitung (S. 4, 5, 7, 16, 17), je 16 Rasten, Uhrzeigersinn = aufsteigend:
  S1 Normal (Sonne, Pos. 7): -7..-1, N(=20 °C), +1..+8 (1 K/Raste; Skalenenden -7/8+ unten nebeneinander)
  S2 reduziert (Mond, Pos. 8): -9..-1, N(=14 °C), +1..+6 (1 K/Raste)
  S3 Trinkwasser (Pos. 10): 0, 32, 34 .. 60 (2 K/Raste)
  S4 Programmwahl (Pos. 5): 6 Programme (Abschalt/Frost, Normal-Abschalt, Normal-Absenk, Dauer-Normal, Dauer-Absenk, nur WW) + unten 10 Diagnosestellungen 1-10 = 16
  S5 Neigung (Pos. 4): 0,2 .. 2,6 (Grundeinst. 1,2); 13 Werte bei 0,2er Schritten -> 3 Rasten unklar
  S6 Niveau (Pos. 2): -12 .. +33 in 3er-Schritten (Grundeinst. 0)
  LEDs (Pos. 9/11): grün = Absenk/reduziert/WW-Betrieb, rot = Trinkwassererwärmung aktiv.
- S1 (Normal) gemessen: gemeinsam Pin 16 (Anode), Bitleitungen Pin 1/2/3/4 = Bit 0/1/2/3, je Kontakt Diode.
  Rein binär: Code = Einstellung + 7 (-7 -> 0, N -> 7, +8 -> 15), Wrap +8 -> -7 sauber.
  Ruhebild-Paare ohne Bitleitung (LED-Kandidaten): 7>6 8>6 9>6 10>12 11>13. Pin 5 und 10 hängen an Bitleitungen.
- S2 (reduziert) gemessen: gemeinsam Pin 10, gleiche Bitleitungen 1-4, rein binär: Code = Einstellung + 9 (-9 -> 0, N -> 9, +6 -> 15), Wrap sauber.
  10>12 bleibt in allen S2-Stellungen bestehen (kein Schalterkontakt).
- S3 (Trinkwasser) gemessen: gemeinsam Pin 5, Bitleitungen 1-4, rein binär: 0 -> 0, 32 -> 1, 34 -> 2 .. 60 -> 15 (Code = (T-30)/2), Wrap sauber.
  Dekoder: panel_scan/dec.py <common-pin> <start-marker>.
  Nach S1-S3 bleiben im Bild nur 7>6 8>6 9>6 10>12 11>13; S4-S6 (Werkseinst. Neigung 1,2 / Niveau 0 = sicher nicht alle Code 0)
  tauchen auf Bitleitungen 1-4 nicht auf -> vermutlich zweite Gruppe (Pins 6-9, 11-15?).
- S4 (Programmwahl) gemessen: gemeinsam Pin 16 (wie S1!), aber zweite Bitgruppe: Pin 15/14/13/12 = Bit 0/1/2/3 (umgekehrte Reihenfolge).
  Dauernd Abschalt -> 0, dann jede Raste +1 bis 15, Wrap sauber.
  Reihenfolge bestätigt: 0 Dauernd Abschalt, 1 Normal/Abschalt, 2 Normal/Absenk, 3 Dauernd Normal, 4 Dauernd Absenk, 5 nur WW, 6-15 Diagnose 1-10.
  => Panel ist eine Matrix: Zeilen (Anode, vom µC aktiviert) Pin 16/10/5/(11?) x Spalten Gruppe A = Pin 1-4, Gruppe B = Pin 15-12.
     Zeile 16: A=S1, B=S4. Zeile 10: A=S2, B=? (10>12 = Code 8). Zeile 5: A=S3, B=? (Code 0). 11>13 = Zeile 11 Gruppe B Code 4
     (passt zu Niveau 0 = (0+12)/3 = 4 -> S6?). 7>6 8>6 9>6: Rolle offen (LEDs?).
- S5 (Neigung) gemessen: Zeile Pin 10, Gruppe B (15/14/13/12), rein binär 0..15, Wrap sauber. 0,2 -> Code 0.
  Bestätigt: vorher Werkseinst. 1,2 = Code 8; 0,2 = Code 0 -> 8 Rasten für 1,0 (0,125/Raste), 2,6 wäre linear erst Code 19 -> Skala nichtlinear oder anders beschriftet; Aufdrucke offen.
  S6 vorher Werkseinst. 0 = Code 4 (bestätigt). S1-S4 und S6: Code 0 liegt links unten; S5 nicht.
- S6 (Niveau) gemessen: Zeile Pin 11, Gruppe B, rein binär: Code = (Niveau+12)/3 (-12 -> 0, 0 -> 4, +33 -> 15), Wrap sauber.
- MATRIX KOMPLETT (alle Schalter rein binär, Uhrzeigersinn = +1):
    Zeile 16: A=S1 Normal (Code = Einst.+7)      B=S4 Programm (Abschalt=0)
    Zeile 10: A=S2 reduziert (Code = Einst.+9)   B=S5 Neigung (0,2=0)
    Zeile  5: A=S3 Trinkwasser (0=0, 32=1..60=15) B=leer
    Zeile 11: A=leer                              B=S6 Niveau (Code = (N+12)/3)
    Gruppe A Bit0..3 = Pin 1,2,3,4; Gruppe B Bit0..3 = Pin 15,14,13,12. Dioden: Anode Zeile, Kathode Spalte.
  Rest: 7>6 8>6 9>6 (alle stellungsunabhängig) -> LEDs/sonstiges, Test mit "L a k".
- LEDs gefunden (5.12.2026, Probe-Befehl "P <16x L/U/Z>" in panel_scan v2):
  Pin 6 = Masse/Emitter, Pin 9 = LED-Versorgung, Pin 7 = Steuerung rote LED (WW), Pin 8 = Steuerung grüne LED (Absenk).
  Auf der Panelplatine Treibertransistoren: 7>6 / 8>6 sind B-E-Strecken; 9 leitet nach 6 nur, wenn 7 oder 8 hochgezogen.
  Schon ~85 uA (Pull-up an 7/8 bzw. 9) lassen die LEDs sichtbar glimmen.
  Wiederholt + Gegenprobe (7/8 aus -> beide dunkel, Pin 9 kein Strom) bestätigt.
  => ALLE 16 X3-Pins zugeordnet: Zeilen 16/10/5/11, Spalten A 1-4, Spalten B 15-12, LED 6 (GND) / 7 rot / 8 grün / 9 V+.
  Offen: Spannungspegel/Strom an 9 im Original (X3-Messung: 6,3 V / 1,5 V), Polarität der Zeilenansteuerung im Original.
- S5-Skala aus Anleitung S. 7 (Zeichnung Pos. 4, Anlieferungszustand Zeiger oben = 1,2): Aufdrucke 0,2 / 0,6 / 0,8 / 1,0 / 1,2 / 1,8 / 2,2 / 2,6
  mit Zwischenstrichen. Mit Messung (0,2 = 0, 1,2 = 8) und 16 Rasten:
  Code 0..15 = 0,2 0,4 0,6 0,7 0,8 0,9 1,0 1,1 1,2 1,4 1,6 1,8 2,0 2,2 2,4 2,6  (unten 0,1er-Schritte, sonst 0,2er).
  Zwischenwerte 0,4/0,7/0,9/1,1/1,4/1,6/2,0/2,4 sind abgeleitet (nur Striche), Strichabstände der Zeichnung passen dazu.
- Blindtest 5.12.2026: S1-S6 frei eingestellt, panel_scan/stellung.py dekodiert aus dem Log:
  S1 -4, S2 +1, S3 48 °C, S4 Dauernd Normal, S5 1,0, S6 +3 -> stimmt mit der Einstellung überein. Dekodierung damit verifiziert.
- Kabelbelegung bestätigt: X3-Pin n = Scanner-Nr. n (Pin 1-12 = D2-D13, 13-16 = A0-A3). Alle Pin-Nummern oben sind X3-Pins.
  X3-Belegung: 1-4 Spalte A Bit0-3 | 5 Zeile S3 | 6 LED-Masse | 7 LED rot | 8 LED grün | 9 LED-Versorgung |
               10 Zeile S2+S5 | 11 Zeile S6 | 12-15 Spalte B Bit3-0 | 16 Zeile S1+S4. Alle 16 belegt.
- 5.12.2026: Pumpenschalter HK A/B (X2 auf Platine 7458366, Dioden V1/V2): je ein Kontakt über Diode an X3-14 und X3-13
  (= Spalte B Bit 1 und Bit 2, auf der Trimatik-Seite von X3), dritter Anschluss (gemeinsam) direkt nach X4 zum 80C52.
  => 5. Matrixzeile, die nur über X4 läuft (nicht im Panelkabel); 80C52 liest die Pumpenschalter über die Spalten B1/B2.
  Folge für ESP: Pumpenschalter bleiben auf der Trimatik-Seite, funktionieren ohne Panel weiter. ESP-Kontakte (PC847) müssen
  passiv wie Schalter+Diode wirken (nur leiten, wenn ihre Zeile aktiv) -> Schaltplan v3 passt; NICHT aktiv auf Spalten treiben.
  Gemessen: Schalter HK A -> X3-14 (B Bit 1), HK B -> X3-13 (B Bit 2); Dioden Anode Schalter, Kathode X3 (wie Panel);
  Kontakt geschlossen = Abschalt/Frost (❄), offen = Automatik. => Bit 1 = Abschalt. X4-Pin der Zeile: X4 komplett durchmessen.
- X4 komplett (5.12.2026), Tabelle in X4_messtabelle.md "Ergebnis". Kernpunkte:
  * X3-5 und X3-11 sind auf der Platine gebrückt (beide X4-22) -> nur 3 Panel-Zeilen: X4-11 (S1/S4), X4-17 (S2/S5), X4-22 (S3/S6).
  * 4. Zeile X4-16 = Pumpenschalter (X2-3); Matrix also 4 Zeilen x 8 Spalten, Spalten A = X4-26..23, B = X4-12..15.
  * LED: X4-18 Versorgung, 19 grün, 20 rot, 21 Emitter (eigene Leitung, nicht GND X4-5 -> evtl. vom 80C52 geschaltet; prüfen).
  * X4-1,2,3,4,6 auf dieser Platine frei; X1: GND X4-5, 7 V AC X4-7/8, B X4-9, A X4-10.

## Matrix-Scan der Trimatik (Oszi an X4, mit Panel, Heizung an, 5.12.2026; Bilder x4scope/)
- Zeilen aktiv HIGH ~5 V (Ruhe 0 V), nacheinander je 1,0 ms: X4-11 (S1/S4) -> direkt danach X4-17 (S2/S5).
- Scan-Burst zweimal im Abstand ~65 ms, Wiederholung ca. alle 2,1 s (200-ms/div-Bild s05).
- Multimeter-Werte von gestern (6,3 V / 1,5 V) waren Mittelwerte. Oszi: im Normal-Modus keine Samples -> Screenshots.
- Single-Shot (KEY_SINGLE, dann samples) liefert Rohdaten: x4scope/single.py <name> <N>. 3840 Samples/19,2 div; 2 V/div = 25 Zähler/div.
- Zeilenfolge lückenlos je 1,04 ms, aktiv ~5 V: X4-16 (Pumpen) -> X4-22 (S3/S6) -> X4-11 (S1/S4) -> X4-17 (S2/S5). 6/6 Shots gleich.
- Spalte A Bit 0 (X4-26), Panel auf Blindtest-Stellung: HIGH ~4,5 V (Zeile 5 V minus Diode) in den Fenstern X4-22 (S3 = 9, Bit0 1)
  und X4-11 (S1 = 3, Bit0 1), sonst 0 V; in X4-17 (S2 = 10, Bit0 0) LOW -> passt. => Spalten sind Eingänge mit Pull-down
  (Ruhe 0 V), aktive Zeile hebt über Schalter+Diode an. ESP: Optokoppler-Transistor + Diode zwischen Zeile und Spalte reicht.
- Gelegentlich Spalte A0 ~4,5 ms HIGH vor dem Burst (Shot 0/1 ab Bildrand -7,7 ms) -> Herkunft offen.
- X4-18 (LED-Versorgung, = X3-9): ~22,8 V DC konstant (Ripple ±0,4 V). Erst 24,5 V notiert -> KORRIGIERT: CH2 hat in
  5 und 10 V/div einen Offset von +1,7 V gegenüber der GND-Kopplung (mit X4-21 ≈ 0 V als Referenz bestimmt; 1 und 2 V/div
  nur +0,03..0,06 V). Tastkopf 10x bestätigt. => X3-9 führt ~23 V: nie an ESP-Pins; Vorwiderstand sitzt auf dem Panel.
  ACHTUNG: Busmessungen vom 4.12. (5 V/div: 20,8 / 10,4 / 13,1 V) sind evtl. ebenfalls ~1,7 V zu hoch (Kanal/Offset prüfen).
- X4-21 (LED-Emitter, = X3-6): ≈ 0,05 V (1 und 2 V/div), auch bei leuchtender roter LED -> praktisch GND,
  eigene Leitung, aber auf dem CPU-Board an Masse (oder dauerhaft durchgeschalteter Transistor).
- X4-20 (LED rot, = X3-7): statischer Pegel, kein Multiplex. Aus = ~0 V, an = ~4,8 V (2 V/div, LED-Zustand beobachtet).
  Passt zum Uno-Test (Pin 7 HIGH -> rot). Rote LED ging während der Messung aus und wieder an (WW-Bereitung).
- Scan-Zyklus genau (200 ms/div, 3,8 s): Burst bei 0 und +66 ms, Wiederholung alle 1,70 s.
  (Korrektur: +66 ms ist kein zweiter Burst, sondern ein anderes Zeilenmuster, siehe Langzeitlauf Dummy.)
- X4-19 (LED grün, = X3-8): statisch, aus ~0 V (S4 Dauernd Normal), an ~4,8 V (S4 Dauernd Absenk, grün an).
  => Beide LED-Steuerleitungen 5-V-Logik aktiv HIGH, statisch; Emitter X4-21 ≈ GND; Versorgung X4-18 ≈ 22,8 V.
- Oszi-Messung X4 damit vollständig: 4 Zeilen (5 V aktiv HIGH, 1,04 ms, Folge 16-22-11-17, Burst 0/+66 ms alle 1,70 s),
  Spalten mit Pull-down (aktiv 4,5 V), LEDs statisch. Single-Shot-Skript gelegentlich sub=0x3 -> wiederholen.

## Schaltplan v4 (5.12.2026)
- esp32_x3_schaltplan.md + schaltplan_v4.html; v3 in backup/.
- Kern: 24 PC847-Kontakte Zeile -> 1N4148 -> Spalte (statisch), 595-Byte = Schaltercode (U2 = S1+16*S4, U3 = S2+16*S5,
  U4 = S3+16*S6, U5 = LEDs/Pumpen). LED-Leitungen über 10k/20k-Teiler (kein PC817). Panel: Zeilen GPIO 4/5/6 aktiv HIGH,
  Spalten mit internem Pull-down; Panel-LEDs aus 5 V. X3-9 (22,8 V) bleibt auf J1 frei. Bootzustand = alles 0 = Abschalt/Frost.
- Schaltuhr-Kanäle (5.12.2026, passt zu Anleitung S. 11 und TrimatikLogger 11/22/44/88):
  Kanal 1 = Heizkreis A (ohne Mischer), 2 = Heizkreis B (Mischerkreis), 3 = Warmwasserbereitung, 4 = Zirkulationspumpe.
- Entscheidungsstand Architektur: ESP zwischen CPU-Board und X4 (Spalten + A/B auftrennen, Rest durchschleifen,
  Bypass-Relais). Über S4 allein nur grobe Übersteuerung (WW an Heizmodus gekoppelt, keine Zirkulation);
  volle Kontrolle der 4 Kanäle nur, wenn der ESP zur CPU die Schaltuhr spielt (0F 45 beantworten).

## Bus A/B nachgemessen (5.12.2026, Oszi an X4-Abzweig, Schaltuhr gesteckt; x4scope/bus4.json, uart.py)
- CH1-Tastkopfschalter stand auf 1x (korrigiert); Oszi-Einstellungen waren verstellt -> neu gesetzt.
- Pegel (2 V/div, beide Kanäle): Ruhe 5,1 V, Low ≈ 0 V -> 5-V-Bus. 5 V/div zeigt +1,7…2 V zu viel (Offset in
  beiden Kanälen) -> die 6,5 V / 1 V vom 4.12. waren Messfehler.
- CH1: 0F 7F, 0F 45, 1F 2F 00, 1F 3A BE, 1F 36 FF (CPU-Abfragen/-Meldungen). CH2: 80 (auf 0F 7F), FF (auf 0F 45).
- Antwortzeit Schaltuhr: ≈ 0,2–0,3 ms nach Stoppbit der Abfrage (sehr kurz -> Firmware muss Abfragen sofort beantworten).
- Welcher X4-Pin CH1/CH2 war: noch zu bestätigen (Verdacht vertauscht).
- Bus ohne Schaltuhr (Schaltuhr gezogen, CH1 = X4-9 = B, CH2 = X4-10 = A bestätigt): B weiter CPU-Abfragen
  (0F 7F, 0F 45, 1F 26 CB), A konstant 5,05 V -> Pull-ups beider Leitungen auf dem CPU-Board.

## Schaltplan v5 (5.12.2026): ESP im X4-Kabel zwischen CPU-Board und Platine 7458366
- esp32_x3_schaltplan.md + schaltplan_v5.html; v4 in backup/.
- Aufgetrennt: 8 Spalten + A + B über 5 Relais (NC = Bypass). Durch: Zeilen, LED, 7 V AC, GND. 26 PC847-Kontakte (inkl. Pumpen),
  ESP liest Zeilen + Panel-Spalten (Teiler 10k/20k), Bus-Brücke UART1 (CPU) / UART2 (Schaltuhr) mit 4,7-kΩ-Pull-ups auf der J2-Seite.
- Messaufgabe 2 (5.12.2026 ~11:47): Schaltuhr gezogen, Regelung neu gestartet -> Panel-LEDs rot/grün blinken im Wechsel
  = Störungsanzeige (Anleitung S. 22: "Programmwahlschalter verdreht" oder "Störung an der Trimatik").
  Auf dem Bus KEIN 3F-Element; CPU fragt weiter 0F 7F / 0F 45 und sendet reihum 1F 35/26/31/32/33 (3 Elemente je Zyklus).
  => Fehlende Schaltuhr-Antworten werden lokal als Störung angezeigt. ESP muss immer antworten; Bypass-Relais wichtig.
  Offen: nach wie vielen fehlenden Antworten setzt die Anzeige ein, verschwindet sie ohne Neustart wieder?
  Nebenbefund: S4-Diagnosestellungen lösen dieselbe Blinkanzeige aus ("verdreht").
  Ablauf nach Neustart ohne Schaltuhr: kurz rote LED (Brenner an, WW-Heizen), kurz darauf Wechselblinken
  -> Störung schon nach wenigen Sekunden ohne Antwort. Schaltuhr wird nicht im laufenden Betrieb gesteckt,
  ob die Störung ohne Neustart verschwindet, bleibt offen. Folge: ESP muss sofort nach dem Booten antworten;
  sonst Bypass-Relais stromlos lassen, bis die Firmware antwortbereit ist.
- Schaltuhr wieder gesteckt (Heizung aus/an, ~11:50): A antwortet sofort wieder 80 (auf 0F 7F) und FF (auf 0F 45).
  Mit Schaltuhr sendet die CPU je Zyklus ZUSÄTZLICH 1F 2F 00 und 1F 3A xx (5 statt 3 Elemente) -> diese beiden
  gehen nur an eine antwortende Schaltuhr (sie sind für deren Display). 1F 3A = Anzeigewert /2 (lt. früherer Messung):
  nach dem Start D0 -> BE = 104 -> 95 °C, pendelt sich auf den Kessel-Dummy (1F 33 BE) ein.
- Messaufgabe 3, 0F-45-Gegenprobe (5.12.2026, Kanäle an der Schaltuhr nacheinander aus, Log bus_ohne_uhr_log.txt):
  alle ein FF -> Mischer/HK B aus DD (0x22) -> Zirkulation aus 55 (0x88) -> HK A aus 44 (0x11).
  -> Warmwasser aus 00 (0x44, bestätigt 11:56:30). Je Kanal 2 Bits (oberes + unteres Halbbyte),
  1 = Kanal ein. Antwort kommt innerhalb ~20-40 s nach Umschalten an der Uhr (Logger-Auflösung).
  Kanal  Bits: HK A 0x11 · HK B/Mischer 0x22 · Warmwasser 0x44 · Zirkulation 0x88.
- Reaktion auf 0F 45 = 00 (11:57): grüne LED an (Absenkbetrieb -> Heizkreis-Kanäle wirken), rote LED (WW-Heizen) bleibt
  zunächst an, obwohl WW-Kanal aus. Offen: geht sie verzögert aus (laufende Ladung zu Ende) oder ignoriert die CPU den WW-Kanal
  in diesem Zustand (Dummy-Fühler, S4-Stellung)?
- WW-Kanal-Nachweis (12:00–12:03): rote LED blieb wegen Dummy-Speicher (1F 35 38 = 28 °C < Soll) an. S3 -> 0: rote LED aus;
  S3 -> 48 °C bei WW-Kanal aus: bleibt aus; WW-Kanal an (0F 45 -> 44 ab 12:02:32): rote LED geht wieder an.
  => CPU folgt allen vier Kanalbits; eine laufende WW-Ladung wird aber durch Kanal-aus NICHT abgebrochen, nur keine neue gestartet.
- Sensorabfrage an der Schaltuhr (12:07:46–12:09:3x, Abfragen 1–9 + Sonderabfragen durchgeblättert; Log bus_tasten_log.txt):
  6 Telegramme im Fenster erfasst, alle identisch mit Normalbetrieb (0F 7F -> 80, 0F 45 -> 11, 1F 2F 00, 1F 3A BE, 1F 3x reihum).
  => vermutlich PASSIV: Uhr holt sich Werte aus den reihum gesendeten 1F-Elementen, fordert nichts an. (Auflösung dünn,
  Logger hatte 30-s-Lücken.) 1F 35 (Speicher) seit ~12:07 FF statt 38: FF = "kein Wert" (12:01:34 und 12:07–12:09, vermutlich S3 = 0, NICHT WW-Kanal: bei 0F 45 = 00 um 12:05:58 noch 38),
  Uhr zeigt bei Abfrage 5 nichts an (bestätigt). => Abfrage n der Uhr zeigt vermutlich Element 1F 3n
  (1 außen 1F 31, 3 Kessel 1F 33, 5 Speicher 1F 35); FF = Anzeige leer.
- Programmiertest (Uhr geht ~7,5 min vor PC): zwischen 12:13:05 und 12:13:23 (PC) fällt 0F 45 von 11 auf 00 (HK A aus),
  bei Beginn des Programmierens: Programme waren vorher gelöscht, HK A lief nur per Hand-Override; Programmieren beendet
  den Handbetrieb -> Kanäle folgen Programm (leer) -> aus. Bestätigt.
  Erwartet: Mischer-Programm 12:30–12:50 (Uhrzeit) = ca. 12:22:40–12:42:40 PC -> 0F 45 = 22.
- Testgerät: Lithium-Pufferbatterie (3,6 V) der Schaltuhr defekt -> Uhrzeit und Programme gehen bei jedem Aus/Ziehen verloren,
  nach dem Einschalten jeweils auf ca. 12:01 gestellt. Uhrzeit der Uhr also beliebig (am 5.12.2026 ~7,5 min vor PC).
- Anleitung S. 3/11 (OCR): Schaltuhr ab Werk alle Kanäle (HK, WW, Zirkulation) 6.00–22.00 ein; je Kanal max. 4 Schaltzeiträume
  pro Tag; Taste "OM" setzt auf Werkseinstellung zurück; Sommer-/Winterzeit automatisch; Langzeitbatterie puffert.
  => Nach Einschalten mit leerer Batterie (Uhr ~12:01) sind alle Kanäle ein (FF) - passt zum beobachteten Ausgangszustand.
- Mischer-Programm 12:30 (Uhr) schaltet: 0F 45 00 -> 22 zwischen 12:21:37 und 12:22:01 PC. => Uhr führt ihr Programm selbst
  aus und meldet nur das Ergebnis über 0F 45; beim Programmieren selbst keine besonderen Bus-Telegramme (0F 7F -> 80 durchgehend).
- KORREKTUR: Testregelung ist auf Anlagenschema A codiert = 1 Heizkreis ohne Mischer. Kanal HK B/Mischer (0x22)
  hat hier keine Wirkung: Mischerprogramm 12:30 -> 0F 45 = 22, grüne LED bleibt an (HK A weiter aus = Absenk).
  Grüne LED um 11:57 kam also von HK A aus, nicht von HK B. Bit-Zuordnung 0x22 bleibt (vom Kanal der Uhr), Wirkung erst
  in Schema mit Mischerkreis prüfbar.
- Bei Schema A (1 Heizkreis ohne Mischer) relevant für den ESP: Kanäle HK A (0x11),
  WW (0x44), Zirkulation (0x88); HK B/Mischer (0x22) und Pumpenschalter HK B ohne Wirkung -> Firmware: Bit 0x22 einfach
  wie die Uhr durchreichen bzw. setzen, nicht in der Bedienung anbieten. Hardware bleibt (kein Mehraufwand).

## Diagnose-/Codieranleitung (doku/VIESSMAN-TRIMATIK-MCB-DIAGNOSE-4536698.pdf, 57 Scanseiten, S. 4-03 = PDF-Seite 29)
- Codierung wird über die SCHALTUHR eingestellt (S. 4-06): rote + blaue Taste gleichzeitig halten bis "0F:91" erscheint,
  nach ~5 s "01: 00"; Funktionsbereich/-art mit Tasten + Drehknopf; rote Taste beendet. => Codierwerte laufen über den Bus
  A/B (Speicher vermutlich in der CPU) - ESP könnte sie lesen/ändern. Mitschnitt der Codierebene steht aus.
- Codiertabelle S. 4-03 (Anlieferung -> Umstellung), relevant:
  05:08 Vorlauf max 75 °C (Mischerkreis) 00..15 = 35..110 °C · 06:10 Kessel max 85 °C 00..15 · 07:01 Differenztemp. 8 K (6..36 K)
  08:01 Neigung Heizkessel 0,4 · 10:00 Speicherladepumpe kesseltemperaturabhängig / 01 sofort
  12:00 WW nach Zeitprogramm Kanal WW / 01 unabhängig davon (!) · 13:01 Ladepumpe mit Nachlauf · 15:01 mit WW-Vorrang
  16:01 / 27:01 Heizkreispumpenlogik A / B · 17:00 automatische Erkennung HK B (mit Mischer) + Vorlaufsensor / 01 Fehlermeldung
  über Schaltuhranzeige · 20:00 Fernbedienung WS/RS automatisch · 23:00 WW-Bereich 32..60 °C / 01 52..80 °C (ändert S3-Skala!)
  24:00 ohne Kessel-Anfahrschaltung · 26:00 Brenner-Hysterese 4 K · 00:15, 01:00, 11, 14, 21, 22, 25, 40–47 ohne Beschreibung.
- Folgerung: Schema A ergibt sich aus 17:00 (kein Mischerkreis erkannt). Für die ESP-Anzeige von S3: Codierung 23 beachten.
  1F 2F (nur mit Uhr gesendet, bisher immer 00) ist Kandidat für Fehlercode zur Schaltuhranzeige.

## Codierebene mitgeschnitten (5.12.2026 12:38–12:40, Uno-Mitleser bus_sniff, Log bus_sniff/codier_log.txt)
- Mitleser: Uno A4 = B (X4-9), A5 = A (X4-10), GND X4-5; Sketch bus_sniff.ino (Timer-ISR 9615 Hz, 8x Überabtastung, beide Kanäle),
  bus_sniff/log.py gruppiert je Zyklus. Jeder Zyklus beginnt auf B mit Break/00? (Sync), dann 0F 7F.
- Während Codierebene (12:38:50 – ~12:39:55): Uhr antwortet auf 0F 7F mit 84 statt 80 (Bit 0x04 = Codierebene aktiv);
  CPU sendet dann zusätzlich "5F 7F 80" (Bedeutung offen: Quittung/Schreiben?). Beim Blättern KEINE Codierwerte auf dem Bus.
- Nach Verlassen fragt die CPU je einmal 0F 64..67 ab (verteilt über 4 Zyklen): 64 -> A8, 65 -> 11, 66 -> 68, 67 -> 90.
  => Uhr liefert die geänderte Codierung über 0F 64..67 (4 Byte) an die CPU.
  64 = A8 = (06:10)<<4 | (05:08) ✓, 65 = 11 = (08:01)<<4 | (07:01) ✓ -> je zwei 4-Bit-Codierwerte.
  66 = 68, 67 = 90: vermutlich Bitflags (10,12,13,15,16,17,20,23,24,26,27,40-47 …) - Zuordnung per Änderung einzelner Werte klären.
- EINSCHALT-Mitschnitt (12:45:12): CPU SCHREIBT die Codierung an die Uhr: 1F 67 90, 1F 66 68, 1F 65 11, 1F 64 A8
  (je ein Element pro Zyklus, absteigend), keine weiteren 0F-Abfragen beim Start.
  => Master-Kopie der Codierung liegt in der CPU (vermutlich EEPROM); Uhr bekommt sie beim Start (leere Batterie egal),
  Uhr editiert sie in der Codierebene, CPU holt Änderungen per 0F 64..67 zurück. Persistenz in der CPU per Test 13:00 + Aus/An prüfen.
- ESP: zur CPU hin 0F 64..67 wie die Uhr beantworten (nur nach Codierebene nötig), zur Uhr hin 1F 64..67 durchreichen.
  Damit kann der ESP die Codierung lesen (1F 64..67 beim Start) und über den Codierablauf (84 / 0F 64..67) auch ändern.
- Bittest 13:01 -> 13:00 (12:47): Readback 0F 66 68 -> 60 => Codierung 13 (Ladepumpe Nachlauf) = 0F/1F 66 Bit 0x08.
  Übrige Einsen ab Werk: 66 Bits 0x40, 0x20; 67 Bits 0x80, 0x10 (Kandidaten 15, 16, 27 + eine weitere).
- Persistenz (12:48): nach Aus/An sendet die CPU 1F 66 60 -> Codierung bleibt in der CPU gespeichert (nichtflüchtig).
- Bittests 15/16/27 (12:49–12:51, aufbauend, Uhr-Codierebene): CPU liest nach Verlassen der Reihe nach 0F 67, 66, 65, 64
  (je ~2,5 s); erneutes Betreten (84) bricht die Rückleserunde ab, die nächste beginnt wieder bei 67.
  27 -> 00: 0F 67 90 -> 10 => Codierung 27 = Byte 67 Bit 0x80. 15 und 16 ändern Byte 67 nicht -> liegen in Byte 66 auf 0x40/0x20
  (Zuordnung offen, 66 wurde dazwischen nicht gelesen). Byte 67 Bit 0x10 = weitere Werks-01 (undokumentiert, z. B. 40/44/47?).
  Stand Byte 66: 0x40/0x20 = 15/16, 0x08 = 13. Alles wieder Werkseinstellung (67 90, 66 68, 65 11, 64 A8 um 12:51).
- 15/16 aufgelöst (12:52–12:53): 15 -> 00: 66 68 -> 48 => 15 = Byte 66 Bit 0x20; zusätzlich 16 -> 00: 66 -> 08 => 16 = Bit 0x40.
  Zurück auf Werk: 66 68. Bekannt: 66: 0x40=16, 0x20=15, 0x08=13; 67: 0x80=27, 0x10=? (Werks-01); 64: (06<<4)|05; 65: (08<<4)|07.
- 4-Bit-Codierungen bestätigt (12:58–13:04): 05:09 -> 64 = A9, 06:11 -> 64 = B8, 07:02 -> 65 = 12, 08:02 -> 65 = 21.
  => 64 = (06<<4)|05, 65 = (08<<4)|07, Codewert direkt als Halbbyte. CPU liest jedes Byte 2x, volle Rückleserunde ~20 s
  (67,67,66,66,65,65,64,64); erneutes Betreten der Codierebene vorher bricht die Runde ab -> 25 s warten.
- Codierungen 10–26 (13:05–13:16, je 00->01, verlassen, Rücklesen, zurück):
  66: 69 (10), 6A (11, versehentlich), 6C (12), E8 (17); 67: 91 (20), 98 (23), 80 (24: Bit 0x10 KIPPT VON 1 AUF 0), C0 (26).
  => Byte 66 Bit n = Codierung 1n (10..17), Byte 67 Bit n = Codierung 2n (20..27):
     66: 0x01=10 0x02=11 0x04=12 0x08=13 0x10=14 0x20=15 0x40=16 0x80=17
     67: 0x01=20 0x02=21 0x04=22 0x08=23 0x10=24 0x20=25 0x40=26 0x80=27
     64/65: Halbbytes 05,06 / 07,08. Gesamte Codierung 05..27 = 4 Byte. 00, 01, 40–47 werden nicht übertragen.
  24 NICHT invertiert: Uhr zeigt jetzt 24:00 bei 67 = 80. Das Gerät stand vorher auf 24:01 (Anfahrschaltung ein, abweichend
  von der Werkstabelle 24:00); beim Test 01 -> 00 gestellt. Ausgangszustand des Testgeräts: 64 A8, 65 11, 66 68, 67 90.
- STÖRMELDUNG an die Uhr: statt 1F 2F 00 sendet die CPU 3F 2F xx (3F = Element mit Störung):
  17:01 (Mischerkreis-Fehlermeldung, kein Mischer da): 3F 2F 28, dazu 1F 25 90 -> 10 (Bit 0x80 im Relaisbyte weg).
  20:01 (Fernbedienung fehlt): 3F 2F 78. Uhr zeigt Fehler an, Panel-LEDs wechselblinken.
  => 1F 2F = Fehlercode für die Uhranzeige (00 = kein Fehler); Fehler ohne Uhr (Uhr gezogen) erzeugt dagegen keinen Buscode.
  Testgerät bleibt auf Werkseinstellung (24:00) -> 64 A8, 65 11, 66 68, 67 80.
- S4 Diagnose 1–10 (13:25–13:29, Uno-Log): KEINE neuen Abfragen oder Elementtypen. Zyklus bleibt 0F 7F, 0F 45, 1F 2F, 1F 3A, 1F xx reihum;
  nur Werte ändern sich (u. a. 1F 25 30, 1F 26 20/70, 1F 31 0C, 1F 33 0A, 1F 35 3C, 1F 36 1E/18, 1F 3A 00).
  => Diagnose läuft über dieselben 1F-Elemente; ESP muss nur durchreichen. Bekannte CPU-Abfragen an die Uhr komplett:
  0F 7F (80 / 84 Codierebene), 0F 45 (Kanäle), 0F 64..67 (Codierung, nur nach Codierebene).

## Diagnose-Kapitel 5 (Diagnoseanleitung S. 5-03 … 5-10) mit Busmitschnitt abgeglichen
- 1F 26 = eingesetzter Kesselcodierstecker (5.2): CB = "Cb" (Condensola/Rexola/Vitola-biferral) – bestätigt: Cb gesteckt.
  Andere Werte laut Tabelle: 00 kein Stecker, 86/C6 Vitola-biferral-RA Öl/Gas, F0 Atola-RN.
- 1F 25 = Relais-Schaltzustände (5.2, zwei Hex-Ziffern): oberes Halbbyte 0x80 HKP 20B, 0x40 HKP 20A, 0x20 Mischer L2 auf, 0x10 L1 zu;
  unteres 0x08 Zirkulationspumpe 28, 0x04 Speicherladepumpe 21, 0x02 -, 0x01 Brenner T2.
  Passt: 91 Brenner, 98 Zirk., 9D Zirk.+Ladepumpe+Brenner (= WW-Heizen, rote LED), 95 Ladepumpe+Brenner;
  17:01-Mischerfehler 90 -> 10 (20B aus). Auffällig: 20B (nicht 20A) ist im Schema A gesetzt - offen.
- 1F 3n = Sensor-Kennziffer n (5.3.1): 1 ATS außen, 2 VTS Vorlauf (nur HK B), 3 KTS Kessel, 5 STS Speicher, 7 RTS Raum (RS-Fernbed.);
  4, 6 ohne Anzeige; FF = nicht vorhanden. In S4-Teststellung 1/2 trägt dasselbe Element die Sollwerte (5.3.2):
  Stellung 1: 2 VTS-Soll, 3 KTS-Soll, 5 STS-Soll; Stellung 2: 1 Niveau B, 2 Neigung A x10, 3 Neigung B x10, 4 Differenztemp.,
  5 Raumsoll normal, 6 Raumsoll reduziert. (Diag-Mitschnitt 13:25: 1F 33 0A = Neigung 1,0 x10 passt; Rest zu grob abgetastet.)
- 3F 2F xx = Störung für die Uhranzeige (5.1.2): oberes Halbbyte = Sensor-Kennziffer, unteres 8 = Unterbrechung / 0 = Kurzschluss.
  Gemessen: 28 = Vorlaufsensor Unterbrechung (17:01), 78 = Fernbedienung WS/RS Unterbrechung (20:01). ✓
- S4-Teststellungen (5.1.3): 1/2 Sollwert-Abfrage, 1–3 Fehlermeldung über Uhranzeige, 4 Brenner+HKP aus/ZP ein, 5 Brenner ein,
  6 HKP 20B, 7 HKP 20A, 8 Speicherladepumpe, 9 Mischer auf, 10 Mischer zu (LEDs blinken). 1F 25 zeigt dann den Relaistest.
- 5.3.2 bestätigt (13:35–13:39, Knöpfe: S1 N=20 °C, S2 N, S3 48 °C, S5 1,2, S6 0; S4 erst Teststellung 2, dann 1). Alle Werte /2:
  Teststellung 2: 1F 31 00 (Niveau 0 ✓), 1F 32 18 = 24/2 = 12 = Neigung A 1,2 x10 ✓, 1F 33 00 (Neigung B, kein Mischer),
                  1F 34 10 = 8 K Differenztemp. ✓ (Cod. 07:01), 1F 35 28 = 20 °C normal ✓, 1F 36 1C = 14 °C reduziert (S2 N).
  Teststellung 1: 1F 32 00 (VTS-Soll, kein Mischer), 1F 33 0A = 5 °C KTS-Soll (in Test kein Bedarf?), 1F 35 60 = 48 °C STS-Soll ✓ (S3),
                  1F 34 0A, 1F 36 18 undokumentiert.
  In den Teststellungen tragen 1F 25/1F 26 andere Werte (St. 2: 00/00, St. 1: 30/20) - nicht Relais/Codierstecker.
  => Kennziffern-Elemente 1F 3n: Wert/2 = °C bzw. Neigung x10. Knopfstellung S2 "N" = 14 °C.

## PCB (5.12.2026)
- Entscheidung: Schaltelement bleibt PC847 (nicht 74HC4066): 4066 würde bei stromlosem ESP-Board die Panel-Zeilen
  über die Schutzdioden in die tote 5-V-Schiene belasten -> Bypass nicht mehr sicher. Optokoppler sind stromlos passiv.
- PCB-Entwurf zurückgestellt, bis der ESP32-S3-Klon nachgemessen ist (Stiftleistenabstand und Pinbelegung; KiCad hat keinen
  DevKit-Footprint). Werkzeuge vorhanden: KiCad 9 (pcbnew-Python), Freerouting 1.9; skriptbasierter Ablauf
  (gen_pcb.py place/finish, drc.sh, make_fab.sh).
  Auf die Platine: 2× IDC-Wannenstecker 2x13 (J1 CPU, J2 Platine), 5 Relais 2xUM, ULN2003A, 4× 74HC595, 7× PC847, 26× 1N4148,
  Teiler, Bus-Brücke (2× BC547), TFT-Anschluss, DevKit als Steckmodul.

## Display (5.12.2026, Kandidat, noch nicht entschieden)
- Korrektur: Panel und Schaltuhr bleiben original; Display als Add-on / Ausschnitt im vorhandenen Kunststoff. Touch erwünscht.
- Verworfen/betrachtet: 2,4" ILI9341 TN + XPT2046 (kein BL-Transistor, TN-Blickwinkel), Waveshare 3,52" s/w (kein Touch),
  Farb-E-Paper (16 s Refresh), OLED (Einbrennen), NFC-E-Paper (nur per Handy).
- Kandidat: Good Display GDEY031T10-T21, 3,1" E-Paper s/w 240x320 hoch, UC8253 (SPI) + kapazitiver Touch FT6336U (I2C 0x38),
  Adapter ESP32-FTS02-CV031 (Boost-Schaltung, 3,3 V). Unterlagen in doku/display/ (CAD-PDF, Arduino-Demo A32-...rar).
  - Maße: Glas 53,24 x 73,80 x 1,53 mm; Sensor-VA 47,44 x 63,12; EPD-AA 47,04 x 62,72. Flexe unten (EPD 25p 0,3 mm, Touch 6p 0,5 mm:
    1 GND, 2 VDD, 3 RST, 4 INT, 5 SDA, 6 SCL). Frontausschnitt ≈ 48 x 64 mm, ≥ 2,5 mm Auflagerand.
  - Refresh laut Hersteller: voll 3 s, schnell 1,5 s (Demo: E5=5A ≈ 1,0 s, E5=6E ≈ 1,5 s), Teil 0,4 s (PSR 1F 8E, E0 02, E5 79, CDI D7,
    Fenster 0x91/0x90/0x92). Deep Sleep 0x07 A5 braucht Hardware-Reset zum Aufwachen; jede Init der Demo macht RST.
  - Demo-Pins (ESP32-L/WROOM): BUSY 13, RES 12, DC 14, CS 27, SPI VSPI 18/23 @10 MHz; Touch per Bit-Bang-I2C SDA 32, SCL 33, RST 39?, INT 36.
  - Entwurf S3: MOSI 11, SCLK 12, CS 10, DC 9, BUSY 14, Touch SDA/SCL 43/44 (Hardware-I2C), Touch-RST an EN, INT abfragen.
    EPD-RST: an EN nur, wenn Firmware statt Deep Sleep nur Power-off (0x02) nutzt; sonst eigener GPIO (z. B. 48 ohne RGB-LED).
- Adapter-Schaltplan ESP32-FTS02 (doku/display/ESP32-FTS02_SCH-20250819.pdf; gilt für die 24p-0,5-mm-Version, CV031 = 25p/0,3 mm
  vermutlich gleich, nicht bestätigt):
  - Pi-Leiste P1: 1 3,3 V, 6 GND, 11 RES, 18 BUSY, 19 MOSI, 22 D/C, 23 SCK, 24 CS, 31 TP_SCL, 33 TP_SDA, 35 TP_INT, 37 TP_RST
    (3 SD_CS, 5 FL_EN, 21 MISO nur SD-Karte). Versorgung EPD+Touch aus externen 3,3 V (U1 RT9193 nur Frontlicht).
  - BS über R17 0 Ω fest auf GND (4-Draht-SPI); Touch-I2C hat 10k-Pull-ups (R24/R25); SD_CS/MISO 47k Pull-up.
  - Schalter P3 "Resistance_select": 0,47 Ω für UC-Treiber (UC8253!), 2,2 Ω für SSD.
  - Touch-FPC P7: 1 GND, 2 VDD, 3 RST, 4 INT, 5 SCL, 6 SDA; Panel-Zeichnung: 5 SDA, 6 SCL -> SDA/SCL vertauscht? offen.
  - Anschluss S3 (Entwurf): P1-19 <- 11, P1-23 <- 12, P1-24 <- 10, P1-22 <- 9, P1-18 -> 14, P1-11 <- 48 (oder EN),
    P1-33 <-> 43, P1-31 <- 44, P1-37 <- EN, P1-35 offen (Touch per I2C-Register 0x02 pollen), P1-1 3V3, P1-6 GND.
  - Stiftleisten (6.12.2026, aus der Netzliste im Adapter-Schaltplan; Produktfoto: Arduino-Uno-Shield-Format, Stifte auf derselben
    Seite wie die Pi-Buchse). Alle Signale liegen parallel zur Pi-Leiste:
    - P9 "IOL" 8p (Uno D0-D7): 1-4 T0-T3 frei, 5 BUSY, 6 RES, 7 D/C, 8 CS.
    - P8 "IOH" 10p (Uno D8-SCL): 1 RXD, 2 TXD, 3 SPI_SS (alle frei), 4 SCK, 5 MISO, 6 MOSI, 7 GND, 8 3,3 V, 9 SD_CS, 10 FL_EN.
      Achtung: Aufdruck "SDA/SCL" an Pin 9/10 ist NICHT der Touch-I2C, sondern SD_CS/FL_EN.
    - P10 "A" 6p (Uno A0-A5): 1 TP_INT, 2 TP_RST, 3 TP_SCL, 4 TP_SDA, 5/6 frei.
    - P11 "POWER" 8p: 1 5 V (VIN), 2+3 3,3 V, 4+5 GND, 6 RESET, 7 A19, 8 A18 (6-8 frei).
    - 5 V NICHT anlegen: speist nur Frontlicht-Boost (LT1615, FL_EN mit R3 10k an 5 V -> wäre dauerhaft an) und RT9193.
    - Uno-Raster: Versatz 160 mil (4,06 mm) zwischen IOL und IOH beachten -> KiCad-Footprint "Arduino Uno Shield" nehmen.
  - Entscheidung 6.12.2026 (nach Prüfung der Einbaulage): Display UND Adapter sitzen abgesetzt von der Hauptplatine.
    Anschluss bleibt J3 = Wannenstecker 2x20 (Pi-Belegung) + 40-pol. IDC-Flachband zur Pi-Buchse des Adapters.
    Die kurzzeitige Variante "Adapter per Stiftleisten direkt auf der Hauptplatine" ist zurückgenommen.
    Adapter mechanisch eigenständig befestigen (Abstandsbolzen), damit das Kabel nicht an den Flexen zieht.
  - Präzisierung 6.12.2026: 40-pol. Kabel zu unhandlich. J3 = Wannenstecker 2x6 + 12-pol. IDC-Flachband (Pfostenbuchse nur
    auf der Hauptplatinenseite). Adapterseite: Stiftleiste 2x20 in die Pi-Buchse, 12 Adern von Hand angelötet. Belegung (Ader = J3-Pin):
    1 3V3 -> P1-1 | 2 GND -> P1-6 | 3 SCK (12) -> P1-23 | 4 GND -> P1-9 | 5 MOSI (11) -> P1-19 | 6 CS (10) -> P1-24
    7 D/C (9) -> P1-22 | 8 BUSY (14) -> P1-18 | 9 RST (EN) -> P1-11 UND P1-37 (an der Stiftleiste brücken) | 10 GND -> P1-14
    11 TP_SDA (43) -> P1-33 | 12 TP_SCL (44) -> P1-31.  TP_INT (P1-35) nicht verdrahtet (kein GPIO frei, Touch per I2C pollen).
    GND neben SCK/MOSI und vor dem I2C, damit das Kabel auf Distanz störfest bleibt. Beide Resets hingen schon an EN -> eine Ader reicht.
  - 12-pol. Wannenstecker gibt es nicht -> 14-pol.: WSL 14W (90°), PFL 14, AWG 28-14G 3M (6.12.). Adern 1-12 wie oben,
    zusätzlich 13 GND -> P1-20, 14 GND -> P1-25.
  - Änderung 6.12.2026 (RGB-LED des Klons an IO48 geprüft, Pinbelegung = DevKitC-1 laut Produktbild):
    Relais fest an GPIO38, Lötbrücke JP1 entfällt. Ader 14 wird Touch-INT: J3-14 = GPIO3 -> P1-35 (statt GND -> P1-25).
    GPIO3 = Strapping nur für JTAG per eFuse, ab Werk ohne Wirkung. GPIO46 bewusst nicht für INT (INT ist im Ruhezustand
    high, 46 high beim Booten verhindert den Download-Modus).

## Platine X4-Board v1.0 (6.12.2026)
- KiCad-Platine in hardware/x4_pcb/ (Generator gen_pcb.py): 140 x 128 mm, 2 Lagen, THT,
  Freerouting (≈ 40 min), DRC 0 Fehler / 0 offen, check_nets.py (unabhängig, gegen Schaltplan v5.1) OK. Gerber in fab/.
- Annahme DevKit-Klon (noch nicht nachgemessen): 28 x 63,5 mm, Reihenabstand 25,4 mm, Pinbelegung DevKitC-1 -> DK_ROW.
- Abweichungen zum Schaltplan: 1 Freilaufdiode für alle 5 parallelen Spulen; Relais fest an GPIO38 (JP1 entfallen);
  100n je 595 + an 5 V/3V3/J3 (8 Stück); IO43 fest am rechten Rand entlang verlegt.
- 230 V: DRC-Regel 6 mm AC <-> Rest, 2 mm L <-> N, Frässchlitz unter dem IRM, keine Massefläche im Primärbereich.
- Umbau 6.12.2026: C1 470u an den 5-V-Pin des DevKit (vorher weit weg neben X1), C2 an 3V3 oben. J1 nicht mitten auf der Platine, sondern an den Rand -> J1 und J2 nebeneinander an der
  Unterkante, Relais K1-K5 in einer Reihe darüber, J3 am rechten Rand. 5-V-Laborklemme X2 entfällt (alles
  wird über den 230-V-Blockwandler versorgt). Bestückungsdruck zeigt an jedem Bauteil Kennung + Wert.

## Platine X4-Board v2.0 – Einschub (6.12.2026)
- In der Original-Regelung ist über dem CPU-Board ein Einschub frei: B max. 143,5 mm, A max. 100 mm Tiefe,
  links/rechts je 4 mm frei für die Führungsschienen (Kunststoff), lichte Höhe 50 mm, Vorderkante frei (5–10 mm
  Überstand erlaubt). J1, J2, J3 an die Hinterkante (B).
- Umsetzung in gen_pcb.py (W/H 143,5 x 100, RAIL 4): Schienenstreifen ohne Bauteile und Kupfer; X1/F1/RV1 hinten links,
  IRM längs links mit U-Schlitz; J1, J2, J3 (jetzt stehend, WSL 14G) nebeneinander hinten; Relais davor; 3 Zeilen
  595 + 2 x LTV847 in der Mitte, Zeile X4-16 links vorne; DevKit rechts vorne um 180° gedreht (Antenne über die
  Vorderkante, USB nach hinten, J1-Reihe des DevKit rechts); Teiler unter dem DevKit.
- Widerstände jetzt 1206 SMD (zugelassen), 1N4148/BAT85 stehend. Bestellliste: RND 1206 1 …, WSL 14G.
- 5 V zum DevKit fest vorverlegt (C1 sitzt links neben dem DevKit, 5-V-Pin ist rechts; Freerouting fand am rechten
  Rand keinen Weg). DRC 0 Fehler / 0 offen, check_nets OK, Gerber neu.
- USB des DevKit zeigt nach hinten: Kabelstecker kann mit dem Flachkabel an J3/J2 kollidieren (Flashen mit
  abgezogenem J3 oder Winkelstecker, später OTA).
- 6.12., Umbau v2.0: 230-V-Block nach vorne links (X1 an der Vorderkante, Stecker von vorne; IRM um 180°
  gedreht, RV1 neben dem Modul), J3 quer ganz links an der Hinterkante (J3, J1, J2), Dioden auf 1206-Pads
  (LL4148 / BAT43 MiniMELF; Reichelt hat keine 1N4148 im 1206-Chip). X1 steckbar: Footprint MSTB 2,5/2-GF-5,08
  (Platz für Flansch), bestückt MSTBA 2-G 5,08 + Stecker XPC 2-ST 5,08 (Push-X) – Reichelt führt kein GF/STF/FKC.
  MC/IMC 3,81 verworfen (IMC-Stecker hat Stifte = offene 230 V am Kabel; 3,81 nur ~160 V). Flachsteckhülsen
  vollisoliert 6,3 mm (notfalls 6,3; 4,8 vollisoliert gibt es nur blau 1,5–2,5 mm²).
  Sperrflächen um 230 V vergrößert (Massefläche/Freerouting halten die 6-mm-Regel sonst nicht). DRC 0/0, Netzliste OK.
- 6.12.: vorne zu wenig Platz für den Stecker -> 230-V-Block wieder hinten links, X1 (MSTBA 2-G 5,08,
  ohne Flansch – unnötig) an der Hinterkante, Stecker von hinten; F1/RV1 davor, IRM längs dahinter.
  J3/J1/J2 an der Hinterkante nach rechts gerückt, Zeile X4-16 nach vorne links, Relaistreiber + Bus-Brücke hinter dem
  DevKit. DRC 0/0, Netzliste OK.
- 6.12.: J1–J3 gewinkelt (WSL 26W / 14W, Kabel nach hinten), Relais/Treiber/Bus-Brücke etwas nach vorne. Widerstände
  1206 mit echten Reichelt-Nummern (Walsin WR12X…, Yageo 20k, 2,2k als SMD 1/4W 5 %); die vorher eingetragenen
  „RND 1206 1 …“ gibt es nicht. Bestellliste vollständig. DRC 0/0, Netzliste OK.
- 6.12.: Dummy gebaut: 4-mm-Schienen passen, Gesamtbreite besser 143,0 mm -> W = 143,0.
- Dummy 1,5 mm dick passt mit Spiel, Kunststoffnoppen in der Nut klemmen -> Standarddicke 1,6 mm.
- 6.12.: Randstreifen links/rechts auf 5 mm vergrößert (better safe than sorry), RAIL = 5.
- 6.12. Review (unabhängig): Verdikt "nicht fertigen lassen, bevor C1/C2 geklärt":
  C1 Bypass hängt an gesunder Firmware (hängende FW hält Relais/595; Q2/Q3/Optos hängen auch im Bypass am Originalbus) ->
  Relais über Watchdog/Ladungspumpe, ESP-Seite auf NO-Kontakte, Bypass-Jumper. C2 Teiler 10k/20k belasten bei stromlosem
  ESP (Schutzdioden) Bus und Spalten (~7,5 kΩ) -> Bus-Pull-up der CPU messen, Lasttest, Teiler hochohmiger.
  Weiter: Antwort-Timeout/Fehlerverhalten der CPU unbekannt (Uhr-Emulator auf Ersatzgerät), Mitternachts-Bit A4 statt 84,
  Codier-Schreibpfad gefährlich, IO47-High-Pegel knapp (2,74 V vs. 2,48 V), GPIO43/44 = UART0 des DevKit (Touch-I2C!),
  SCK/MOSI-Serienwiderstände, LED-Leitungen X4-19/20 lesen (Fehlerblinken), Isolierfolie unter der Platine.
- A0-"Vorsignal" (Review, aus x4-26_0/1.json): kein 4,5-ms-Puls, sondern Ende einer langen HIGH-Phase (Fenster = Pretrigger),
  Pegel = Zeile minus Diode, Flanke wie Slot-Ende, endet exakt 3 Slots vor Trigger. Hypothesen: A) Zeile X4-22 lange HIGH
  (über S3 = 9, Bit0 = 1), B) CPU-interne weitere Matrixzeile (Codierstecker 0xCB / DIP). Test: CH1 X4-26, CH2 X4-22, 2 V/div,
  200 ms/div; oder S3 auf geraden Wert stellen (A -> verschwindet).
- 6.12. Uhr-Emulator (bus_emu/, Uno: B an A4, A über BC547 an A5, Schaltuhr abgezogen), Log bus_emu/emu_log.txt:
  Emulator ersetzt die Uhr problemlos (80/11). Antwortfenster: 1,0 ms nach Stoppbit-Mitte ok, ab 1,4 ms ignoriert
  (Blinken). Ausfall: 3/6/12/25 s ohne Antwort -> keine Störung; dauerhaft -> Blinken nach ≤ 55 s; erholt sich selbst.
  Kanalbyte 11 -> 1F 25 = 90 (mit echter Uhr 9D). Störung nicht auf dem Bus sichtbar (1F 2F bleibt 00).
  Folge: Review-Punkt I1 entschärft (Toleranz ≥ 25 s), aber jede Antwort hart ≤ 1 ms -> Antwort im RX-ISR, kein Durchreichen.
- 6.12. Bus-Pull-ups (Multimeter, Schaltuhr gesteckt, Ruhewerte zwischen Einbrüchen):
  B X4-9: U0 4,98 V, mit 4,7k nach GND 2,16 V -> Pull-up ≈ 6,1 kΩ. A X4-10: 4,98 / 2,0 V -> ≈ 7,0 kΩ.
  Stromloser ESP (Teiler 10k/20k über Schutzdiode ≈ 7,5 kΩ): B ≈ 2,7 V, A ≈ 2,6 V Ruhepegel -> zu knapp (Review-Punkt C2 bestätigt).
  Mit laufendem ESP (30 kΩ) ≈ 4,1 V. => Abgriffe hochohmig (≈ 100k/200k) oder hinter die Relaiskontakte.
- 6.12. 20:35 Spaltenlast (Oszi, CH1 X4-26, CH2 X4-22, 2 V/div, 0,8 ms/div, S3 = 7; x4scope/c2_ohne_*, c2_68k_*):
  ohne Last: Zeile 5,04 V, Spalte 4,48 V im X4-22-Slot; mit 6,8 kΩ X4-26 -> GND: Zeile 4,88 V, Spalte 4,24 V.
  => Spalten/Zeilen werden kräftig getrieben, Teilerlast unkritisch (C2 betrifft nur den Bus).
- A0-"Vorsignal" geklärt: X4-22 selbst ist vor dem Burst lange HIGH (Shots 0/1: HIGH bis -2,07 ms), A0 folgt über S3
  (Stellung 7, Bit0 = 1) -> Hypothese A aus dem Review bestätigt. Firmware: Spalten nur in den Burst-Slots auswerten.
- 6.12./7.12. Mitschnitt über Mitternacht, Ersatzgerät (bus_sniff/mitternacht_log.txt, 20:50 bis nach 0:00, Uhr gestellt, kein Programm):
  0F 7F -> A0 statt 80 von 23:58:45 bis 23:59:44 (PC-Zeit; Uhr geht ≈ 1¼ min vor) -> Mitternachtsbit = 0x20, ≈ 60 s lang,
  kein A4 (das wäre 0x20|0x04 in der Codierebene). Sonst keine neuen Abfragen/Meldungen, 1F 25..37 Werte konstant, keine Lücken.
  Kanalbyte (0F 45) FF -> 00 um 21:58:46 PC-Zeit ≈ 22:00 Uhrzeit -> vermutlich Grund-/Werksprogramm der Uhr (Tag bis 22:00).
  Firmware: 0F 7F der echten Uhr durchreichen bzw. Bit 0x20 übernehmen; ESP-eigene Uhr nur als Rückfall.

## Platine X4-Board v2.1 (7.12.2026, Schaltplan v5.2)
- Review-Befunde eingearbeitet: ESP-Treiber (Optokoppler-Dioden, Bus-Sender) an den NO-Kontakten der Relais (im Bypass
  nichts vom ESP an den Originalleitungen); Hardware-Watchdog 74HC123 an RCLK (≈ 0,45 s) schaltet Q4 in Reihe zu Q1 und
  /OE der 595, EN löscht; Bypass-Jumper JP1 in der Spulenversorgung; Teiler 100k/200k (Bus stromlos ≈ 4,7 V statt 2,7 V,
  IO47-High ≈ 3,1–3,3 V); Touch-SCL IO44 -> IO0 (IO44 = U0RXD, von der USB-UART-Brücke getrieben); RCLK IO8 -> IO45
  (100k nach GND, Strapping LOW); LED X4-19/20 an IO8/IO18 (Teiler); 47 Ω in SCK/MOSI zum Display; D2 entfällt.
- Handlöt-Variante: DRC 0/0, Netzliste OK, Fertigungsdaten in hardware/x4_pcb/fab/.
- PCBA-Variante (7.12.: komplett SMD inkl. Wandler, nur Stecker THT): IRM-03-5S,
  Omron G6K-2F-Y (Belegung = Axicom IM laut Datenblatt K106-E1-11), LTV-847S, 74HC595D/
  74HC123D, MMBT3904, Sicherung JFC2410-0500TS (träge), Varistor CU4032K275G2 (eigener Footprint), SMD-Elko 470 µF.
  Gewinkelte SMD-Wannenstecker und SMD-Buchsenleisten 1×22 gibt es nicht als Standard-SMD-Teile -> J1–J3, X1, DevKit-Buchsen, JP1 THT.
- DevKit-Maße (DK_ROW usw.) weiterhin Annahme -> am Klon nachmessen, dann beide Varianten neu routen.

## Relaistest S4-Diagnose 5–10 (7.12.2026 09:23–09:34, Uno-Mitleser, bus_sniff/relais_test_log.txt)
- Ziel: Bitlage 20A/20B in 1F 25. Stellungen laut Knopfbeschriftung 6, 7, 5, 8, 9, 10 je ≈ 30 s, bei jeder klickt ein Relais.
- Ergebnis: Im Diagnosebetrieb überträgt die CPU über 1F 25/1F 26 KEINEN Relaisstatus. Gemessen (1F 25 / 1F 26):
  5: 30/20 · 6: 30/20 · 7: 68/80 · 8: C8/FF · 9: 00/70 · 10: 30/20 (normal: 90/CB). 1F 31…37 in allen Stellungen wie
  Teststellung 1 (Sollwerte). Bedeutung der Werte offen. LEDs blinken (bekannt).
- Pumpenschalter-Test im Normalbetrieb (S4 Dauernd Abschalt, dann Dauernd Normal; HK A aus, dann HK B aus): 1F 25 bleibt 90.
  Dummy-Fühler: Außen 1F 31 67 = 25,75 °C (/4!), Kessel 1F 33 BF = 95,5 °C, WW 1F 35 3C = 30 °C -> kein Heizbedarf,
  0x80 vermutlich Pumpenlauf wegen Kessel-Übertemperatur. Kein Fühlerumbau (lohnt nicht).
- => Offen: Bitlage 20A/20B bei laufender Heizkreispumpe prüfen. Nur Anzeige betroffen.

## Spalten-Pull-down der CPU (7.12.2026, Multimeter, Regelung aus, am X4-Abzweig gegen X4-5)
- X4-26 (Spalte A Bit 0): 56,5 kΩ, Gegenprobe (Spitzen vertauscht) identisch -> ohmscher Pull-down ≈ 56 kΩ.
- X4-12 (Spalte B Bit 0): 56,2 kΩ, Gegenprobe identisch (erste Messung war ungültig).
- Folge: beide Spaltengruppen ≈ 56 kΩ ohmsch. Für 4,2 V an der Spalte genügen ≈ 80 µA; Optokoppler mit 1 mA LED (2,2 kΩ) und CTR ≥ 50 % liefert ≥ 0,5 mA
  -> > 6-fache Reserve, 2,2 kΩ bleibt. Messaufgabe 5 damit weitgehend erledigt (Muster-Kanal nur noch als Bestätigung).

## 1-Wire DS18B20 Vor-/Rücklauf (7.12.2026) -> Board v2.2 / Schaltplan v5.3
- 2 × DS18B20 (vorhanden, offene Kabelenden) an einem 1-Wire-Bus, GPIO20 (nativer USB frei: erstes Flashen über den
  UART-USB des DevKit, danach OTA). J4/J5 = gleiche Steckerserie wie X1, 3-polig, an der Vorderkante gegenüber J1–J3.
- R46 4k7 Pull-up nach 3V3, R47 100 Ω Schutz. Fühler dreiadrig. Fälschungen: Firmware loggt ROM-Code (Familie 0x28,
  echte Maxim-Teile: ROM-Bytes 6/7 = 00 00) und prüft das Scratchpad (Reserve-Bytes 0xFF/0x10) -> nur Warnung.
- 7.12. 10:33–10:42 Echtheitsprüfung der 5 vorhandenen DS18B20 (Uno, ds18b20_check/, Log ds18b20_check/ds18b20_log.txt;
  VDD und Pull-up 4k7 an 3V3, DQ an D2). Alle 5 **Original (Maxim/ADI)**: ROM 28-xx-xx-Ex-00-00-00-CRC, Einschaltwert
  85,0 °C (50 05 … FF 0C 10), Reservebyte 6 = 16 − (T & 15), Reserve 5/7 = FF/10, Busy-Signal, 12 bit 596–626 ms,
  9 bit 74,7–78,4 ms. ROM: 1 28-D8-BE-E5…5E, 2 28-04-C6-E5…B4, 3 28-F2-A8-E5…C7, 4 28-2E-A1-E5…8D (Charge E5),
  5 28-C0-0C-E2…EE (andere Charge E2). TH/TL im EEPROM 7F/80 (harmlos).
  Erkenntnis Sketch: Lese-Slots mit Portzugriff (digitalRead zu langsam -> Busy verpasst); Wackler beim Anklemmen
  verfälschen die ersten Sekunden.
- 7.12. PCBA: Frässchlitz 2 × 17 mm zwischen RV1/F1 und J3 ergänzt. Prüfung mit KiCad-Regeln (clearance +
  creepage, AC ↔ Rest ≥ 6 mm): beide Varianten ohne Verstoß; PCBA vorher RV1 → J3-Pin 1 nur 6–8 mm Kriechweg, jetzt > 15 mm.
  PCBA-NC-Pins 10–13 des IRM ohne Netz (als AC-Netze verletzten sie die AC-Abstandsregel untereinander).
- v2.2 geroutet: Hand DRC 0/0 (U5-3V3 fest vorverlegt, Teiler auch hier nach DevKit-Pins sortiert, um_NC bis y 66,5),
  PCBA DRC 0/0. Fertigungsdaten fab/ und fab_pcba/.
- 7.12. IRM-03-5S-Footprint gegen Mean-Well-Datenblatt geprüft: KiCad-Padreihen ±14,35, Datenblatt Padmitten ±14,035
  (28,07 / außen 30,1, Pad 2,03 × 1,5) -> in gen_pcb.py korrigiert (PCBA), Routing weiterverwendet, DRC 0/0, Kriech/Luft ≥ 6 mm.
- 7.12. Varistor-Footprint (PCBA, CU4032K275G2) nach TDK-Datenblatt korrigiert: Pads 2,8 × 3,5 an ±4,65 (vorher 2,6 × 8,4
  an ±4,5). Datenblatt-Widerspruch D = 10,1 vs. B + C + B = 12,1 -> C = 6,5 genommen. DRC 0/0, Kriech/Luft ≥ 6 mm.
  Datenblätter in doku/ (IRM-03, TDK CU4032).
- 7.12. 12:26–12:41 Mischerschema am Dummy (Widerstand an Stecker 2): keine neuen Abfragen; 20A = 0x40, 20B = 0x80
  per Pumpenschalter bestätigt; Kanal HK B (DD) erreicht die CPU, Wirkung wegen Außen-Dummy 25 °C nicht messbar.
  Details BUSPROTOKOLL.md, Log bus_sniff/mischer_log.txt. Codierung 16/27 wieder 01.
- 7.12. 13:04–13:10 Mischer mit kalten Dummies (außen ≈ −15 °C): Kanal HK B ein -> Mischer taktet auf (E1/C1), aus ->
  zu (D0/C0), Brenner aus. Wirkung von 0x22 damit bewiesen. Alles zurückgestellt, Widerstand an Stecker 2 ab.
- 7.12. X1 (230 V) und J4/J5 (DS18B20) stehend, nichts mehr über die Kanten: X1 = MSTBVA 2,5/2-G-5,08 (320 V) + Stecker
  MVSTBR 2,5/2-ST-5,08, J4/J5 = MCV 1,5/3-G-3,5 + FMC 1,5/3-ST-3,5 (nur 3,3-V-1-Wire, 160 V reicht). Beide Varianten
  neu geroutet: Hand DRC 0/0 (Freerouting mit Optimierer), PCBA DRC 0/0, Kriech/Luft ≥ 6 mm. Bestellliste angepasst.
- 7.12. DevKit-Klon gemessen: Reihen 25,1-25,2 mm (DK_ROW 25,15 statt 25,4), 28 x 57,15 + Antenne ≈ 6, Pin 1 an der
  Antennenseite, USB hinten -> Annahmen bestätigt. PCBA: IRM-03-5S (SMD) wird nicht bestückt -> IRM-03-5 THT wie
  Handvariante. Bestückungsvariante: SMD bestückt, THT-Teile (Stecker, Netzteil) von Hand löten (Abschnitt PCBA in der
  Bestellliste). Beide Varianten DRC 0/0 (PCBA: PS1-Ausgang und SCK fest vorverlegt).
  Konzept-/Schaltplan-Review: kein Verdrahtungsfehler; Firmware-Regeln (595 ohne CS: vor jedem RCLK alle
  4 Bytes neu schreiben, Relais nach Scan-Burst schalten, OTA im Bypass), Hardware-Ergänzungen bewusst nicht übernommen.

## Gerätenummern (9.12.2026)
- Trimatik-MC/B: Nr. 7450 361. Schaltuhr-Platine 7458366 bestätigt. CPU-Platine (80C52): 7458365.
- MQTT/Home Assistant für den Loggerbetrieb (Level 0) vorgemerkt.

## Prototyp v2.3 Inbetriebnahme (17.12.2026)
- Voll bestückt, Versorgung über PS1 (IRM-03-5, 230 V an X1): 5,0 V an C1 ohne DevKit. Vorher stromlos: J1-n ↔ J2-n
  Durchgang alle 26, L/N gegen GND unendlich, 5 V gegen GND kein Kurzschluss.
- hwtest Phase 1 mit IRM-Versorgung bestanden (595-Kette, K5, Watchdog 440 ms, Relais halten bis 40 % / ziehen ab 70 %
  PWM, WLAN). **Phase 1 nur ohne Kabel J1↔J2:** das Kabel überbrückt K5 außen, k5/wd/sweep schlagen dann fehl.
- Phase 2 mit festem 1:1-Kabel und Diagnosestecker bestanden: uart (A und B, Echo IO48) und mx (alle 26 Koppelpunkte,
  K1–K4 trennen). Für mx JP1 gesteckt lassen (Relais müssen anziehen), 5 V über Steckbrett an JP1-2 und an
  J1-11/16/17/22 gleichzeitig – geht in einem Durchlauf. Phase 3 (lv, Spulenstrom) bewusst ausgelassen.
- RGB-LED des Klons hängt an IO48 (Rücklesen Bus A, flackert mit): Lötbrücke „RGB“ am Klon geöffnet, LED bleibt dunkel.
- Dummy-Regelung (J1 = CPU, J2 = Panel), x4esp:
  - Mitlesen: S1–S6, Schaltuhr (0F 7F -> 80, 0F 45 -> FF), LEDs, alle Abfragen 1F xx; Panel = CPU-Sicht.
  - S4-Texte nach Panelaufdruck korrigiert: 1 Normal/Abschalt, 2 Normal/Absenk, 4 Dauernd Absenk. S6 +3 bestätigt.
  - Stufe 3 (nur Schalter): Übernahme in Buspause mit Prüfimpuls nach ≈ 1 s, Sollwerte = Panelstellung.
    Sollwert per Web (S5 1,2 -> 1,4): CPU übernimmt. Panel verstellt (S6 0 -> +3): ignoriert, Hinweis-Meldung.
    JP1 im Betrieb gezogen: nach ≤ 10 s „JP1 gezogen?“, Bypass, CPU sieht wieder Panelwerte, kein Busfehler.
  - Antwortzeit jetzt per Sendezeitstempel (IO48 wegen Störspitzen der Relais-PWM unbrauchbar, lieferte 0 µs): 328 Antworten,
    −363 … −251 µs zum Stoppbitende = 60–170 µs nach der Stoppbitmitte, Reserve ≈ 0,9 ms. 0 Busfehler im Steuerbetrieb.
  - Zu niedrige Eingangspegel (Befund vom 15.12.) traten nicht wieder auf.
- Offen: Stufe 2, Display/Web-UI. Stufe 1 und Langzeitlauf siehe unten.

## Langzeitlauf Dummy, Stufe 1 (12/2026)
- Lauf 1 (≈ 5 h): 0 Busfehler, Prüfimpulse unauffällig. 4× „Keine Schalterabfrage der Regelung mehr erkannt“,
  je ≈ 5 s Bypass, dann wieder aktiv.
- Panel-Diagnose eingebaut (`/status.json` -> `panel_diag`, `/panel_trace`, Ring 256 Flanken, friert nach 3 s ohne Burst
  ein). Lauf 2 (7,5 h): 15 975/15 976 Bursts gültig, 0 Lücken, längster Übernahmeabstand 1891 ms; Bus 0 Fehler,
  Antwortzeit −379 … −193 µs. Trotzdem 2× „Keine Schalterabfrage“.
- **Ursache (Firmwarefehler, nicht Panel/Hardware):** `control::loop()` nimmt `now = millis()` am Anfang, holt
  `matrix::get()` erst danach; dazwischen läuft u. a. der Prüfimpuls (einige ms). Veröffentlicht die Matrix-Task
  (höhere Priorität) in diesem Fenster einen Burst, ist `p.tMs > now` -> `now - p.tMs` läuft unsigned über
  (≈ 4,29·10⁹ > 6000) -> Bypass. Häufigkeit passt: Fenster wenige ms je 10-s-Prüfimpuls, Burst alle 1,70 s
  -> ein Treffer alle paar Stunden. Gleiches Muster an der Prüfung „Panel gelesen“ (Grenze 5000 ms).
- Fix: Alter vorzeichenbehaftet rechnen (18.12.2026 geflasht); danach erneuter Langzeitlauf, siehe unten.
- „Burst bei +66 ms“ ist **keine Wiederholung**: genau ein Burst 16→22→11→17 (je 1,04 ms) pro 1,70 s;
  64 ms danach ein anderes Muster (X4-11+17 gemeinsam 3× ≈ 470 µs, dann X4-16+22 100 ms, X4-16 150 ms, X4-22 970 ms).

## Überlauf-Fix, OTA-Abstürze, DS18B20 (18.12.2026)
- OTA stürzte ab (zwei Firmwarefehler, behoben): 1. Interrupt-Watchdog, weil ein IRAM-Interrupt eine Tabelle aus dem Flash las, während
  der Flash-Cache beim Schreiben aus ist; jetzt `DRAM_ATTR`. 2. Task-Watchdog, weil `ArduinoOTA.handle()` für den ganzen Upload blockiert;
  OTA läuft inzwischen in einem eigenen Task.
- 2 × DS18B20 an J4/J5 erkannt, Fühlertausch im laufenden Betrieb geprüft (Suche jede Minute).
- Außenwert `1F 31`: `81` auf dem Bus, Uhr zeigt −32 °C -> vorzeichenbehaftet /4 (−31,75 °C) bestätigt.

## Schornsteinfeger-Prüfschalter und TÜV-Taste (18.12.2026, aus den Anleitungen)
- Beide sind reine Hardware: Der Prüfschalter liegt in der Spulenversorgung der Relais für Brenner und Pumpen, die TÜV-Taste überbrückt
  den Kesseltemperaturregler auf der Netzseite. Keiner der beiden liegt an X4 oder am Bus, der ESP kann sie weder stören noch auslösen noch erkennen.
- `1F 25` meldet nur den Sollzustand der CPU. Bei „Hand“ stimmt die Anzeige von Brenner und Pumpen deshalb nicht.

## Web-UI auf dem Board (18.12.2026)
- Lasttest 75 s: 104 Antworten, 0 unbeantwortet, 0 Busfehler, Antwortzeit −336 … −156 µs. Ein langsamer Client hält andere Abrufe der
  Seite auf, nicht den Bus.
- Unterspannung (Reset-Grund 9) zählte als Fehler-Reset und konnte die Übernahme sperren. Trat nur auf, wenn das Board bei ausgeschalteter
  Regelung noch halb über USB versorgt war. Korrigiert; ohne USB startet es sauber, ESP aktiv nach ≈ 15 s.

## Codierung über den ESP geschrieben (18.12.2026)
- Code 13 (Nachlauf Speicherladepumpe) 01 -> 00: A8 11 68 80 -> A8 11 60 80. ESP antwortet auf 0F 7F mit 84, CPU quittiert 3× mit
  5F 7F 80 und liest dann 0F 67/66/65/64; nach ≈ 22 s alle Werte abgeholt. 0 Busfehler.
- Nach Aus/Ein sendet die CPU 1F 66 60 -> dauerhaft gespeichert. Danach zurückgeschrieben, die Schaltuhr zeigte wieder Code 13 = 01.

## S4-Diagnose und Blinken (18.12.2026)
- Grün und rot wechseln alle 1,70 s (einmal je CPU-Zyklus), Beginn ≈ 4 s nach dem Umstellen. In Diagnose 4 blinkt nur grün, rot bleibt dunkel.
- Die alte Blinkerkennung lag genau auf der Grenze und übersah „nur grün“. Jetzt zählt nur grün, Takt 1,2–2,3 s.
- Traf der Prüfimpuls auf eine CPU-Abfrage, galt das als fehlendes Relais („JP1 gezogen?“). Jetzt unterscheidet die Firmware Ok, Busy
  und kein Echo, nur Letzteres zählt.

## Durchsicht für den Dauerbetrieb (18.12.2026)
- Hänger-Erkennung (Kick-Abstand > 300 ms -> Bypass, neue Übernahme nach 5 s): mit 600 ms künstlichem Stillstand geprüft.
- Bytes mit Paritäts-/Rahmenfehler werden verworfen, zu spät gelesene Abfragen nicht mehr beantwortet (Grenze 1,0 ms nach dem Stoppbit).
- Codierebene an der Uhr offen -> Bypass bis 30 s nach dem Schließen (am Board noch nicht geprüft).
- Änderungen über die Web-Schnittstelle nur noch per POST und nur von der eigenen Seite.

## RTC am J3-Kabel (18.12.2026)
- DS3231-Modul an einer zusätzlichen Pfostenbuchse auf dem J3-Kabel: Start normal, erkannt nach 61 ms. Ohne Batterie Zeit ungültig, nach
  NTP gestellt. Mit CR2032 hat der ESP die Zeit nach dem Einschalten nach 64 ms, das WLAN erst nach 1,9 s.

## Langzeitlauf nach dem Fix (ab 18.12.2026, 13:46)
- Vollsteuerung mit Kanalwechsel alle 15 min. Zwischenstand nach 2¼ h: kein „Keine Schalterabfrage“, 0 Busfehler, 8829 von 8829 Abfragen
  beantwortet. Noch kein Nachweis: Früher trat der Fehler im Mittel etwa alle 2 h auf. Ergebnis folgt.

## J3 als Erweiterungsanschluss (18.12.2026)
- J3 gilt ab jetzt als Erweiterungsanschluss für Display und weitere I2C-Teile. Belegung unverändert, Regeln, Adressen und Konzept
  in `hardware/x4_pcb/ERWEITERUNG_J3.md`.
- Über dem Einschub des X4-Boards ist ein weiterer frei: gleiche Breite, nur 60 mm tief. Idee: Erweiterungsplatine 143 × 60 mm mit
  Stecker identisch zu J3. Noch zu messen: Höhen, Lage der 60 mm, Kabelweg.

## Dauerlauf bestanden (18. bis 19.12.2026)
- Test-Regelung, ESP steuert: 19,5 h ohne Neustart, 0 Busfehler, 0 Hänger, 38 407 von 38 407 Antworten auf 0F 7F angenommen
  (nachts nur über die Zähler des Boards).

## Firmware 1.0.0 bis 1.2.1, Einbau in eine echte Heizung (19.12.2026)
- Eingebaut mit offenem JP1, nur mitlesend. Die angezeigten Einstellwerte stimmen mit den Knöpfen überein, 0 Busfehler, nichts verworfen.
- 1.0.0: WLAN-Daten im Flash, Einrichtungs-WLAN, Rückfall nach Updates. Der Wechsel in ein anderes WLAN hat am Einbauort geklappt.
- 1.1.0: signiertes Update über die Webseite mit Rückfall-Check, Verlauf-Archiv im Flash und CSV-Export, RTC-Anzeige, Lese-API `/api/v1/status`,
  Werksvergleich und Erklärung der Rohwerte bei der Codierung.
- 1.1.1 über die Webseite eingespielt: Signatur, Probezeit, Meldung und Verlauf nach dem Neustart am Board bestätigt.
- 1.2.0: Beim Umschalten auf ESP-Einstellwerte übernimmt der ESP die Stellungen am Panel.
- 1.2.1: Die Schaltuhr wird laufend gelernt, auch über Neustarts; das Bedienfeld zeigt beim Mitlesen nur Gesehenes statt der ESP-Programme.
- Noch offen: Steuern an der laufenden Heizung, RTC-Batterie nach Aus/Ein, Antwortzeiten während Flash-Zugriffen bei steuerndem ESP.

## Firmware 1.3.0 bis 1.3.2: MQTT, Antwortfrist, Speichern in der Buspause (20.12.2026)
- 1.3.0: MQTT mit Erkennung für Home Assistant, nur senden. Eigener Sender statt esp-mqtt, weil sich dessen Task im vorkompilierten Core nicht an Kern 0 binden lässt.
- 1.3.1: MQTT sendet auch bei steuerndem ESP. Der Status wird unter der Sperre nur noch abgeschrieben, der Text entsteht danach.
- 1.3.2: Antworten bleiben ab 600 statt 1000 µs nach dem Stoppbitende aus, geprüft auch direkt vor dem Senden. Gemessen lagen alle Antworten bei −379 bis −156 µs.
  Einstellungen gehen über eine Warteschlange und werden nur 100 bis 500 ms nach dem letzten Byte in den Flash geschrieben, weil das Schreiben beide Kerne anhält.
- Feldtest MQTT mit 1.3.0 an der Heizung, nur mitlesend, eine Stunde mit Test-Broker: 27 Anmeldungen, 90 Statusmeldungen, 14 Trennungen, Broker stumm, hängend und
  ausgeschaltet. Jedes Mal von selbst neu verbunden, 0 Busfehler, kein Neustart, kleinster freier Speicher 82,5 kB.
- 1.3.2 läuft mitlesend an der Heizung. Noch offen: Steuerbetrieb mit 1.3.x, echtes Home Assistant, WLAN-Abriss bei laufendem MQTT.

## Firmware 1.4.0: abweichende Einstellwerte (23.12.2026)
- Bis zu 8 Einträge legen für Tage und Zeitraum einen anderen Wert auf S1, S2 oder S3 (z. B. Sa 10–14 Uhr Warmwasser 60 °C). Wirkt nur, wenn der ESP die Schalter steuert.
- Der gespeicherte Sollwert bleibt unberührt: Nach dem Zeitraum, nach einem Neustart außerhalb davon und ohne Uhrzeit gilt er von selbst.
- Der Kanal Warmwasser wird nicht mitgeschaltet, die Seite warnt bei Lücken: Bei Kanal aus beginnt keine Ladung (außer Codierung 12:01).
- Nur am PC geprüft (Logiktests, Browsertest gegen den Nachbau). Offen: Steuerbetrieb, dabei eine kurze Abweichung beobachten; ob der Speicher 60 °C im Zeitraum erreicht.

## Firmware 1.4.1: Warmwasser jetzt aufheizen (23.12.2026)
- Knopf auf der Übersicht. Solange er läuft: S4 = nur Warmwasser, HK A/B aus, WW ein, Ziel S3. Grund: Laut Betriebsanleitung S. 4 gibt es bei „Dauernd Abschalt“
  und „Dauernd reduziert“ kein Warmwasser, sonst nur nach Zeitprogramm.
- Die Schalthysterese des Speichers steht in keiner der beiden Anleitungen. Deshalb bis zum Beginn der Ladung, höchstens 2 min, S3 + 6 K.
- Nur am PC geprüft (Logiktests, Browsertest gegen den Nachbau). Offen im Steuerbetrieb: Beginnt die Ladung sofort, auch knapp unter S3? Läuft sie weiter, wenn S3
  danach wieder normal ist? Heizt die Regelung danach wie vorher?

## Firmware 1.4.2: Fehlerbehebungen von Tobias Breitwieser (24.12.2026)
- Fünf Pull Requests (GitHub #1 bis #5): Schaltuhr prüft vor dem Speichern alle vier Zeiträume; die Sicherung nimmt beim Mitlesen die Panelstellung; die erste Übernahme
  speichert keine Diagnosestellung und schickt der Regelung keine leeren Werte; übernommene Schalterwerte werden vor der Übernahme nicht noch einmal vom Panel
  überschrieben; Build auf macOS, PlatformIO-Version fest.
- PC-Tests und Browsertest bestanden. Die Änderungen in `control.cpp` sind nur am Code geprüft, dafür gibt es keinen Test. Nicht am Board erprobt.
- Offen: Lehnt der ESP das Umstellen ab, meldet die Seite trotzdem Erfolg, der Grund steht nur in den Meldungen.

## Display entfällt (24.12.2026)
- Nach Einbau und Nutzung kein Bedarf mehr, die Web-UI genügt. J3 bleibt als Display- und Erweiterungsanschluss, Belegung und Vorarbeit in der README.
  Ein Display wurde nie angeschlossen, die Verdrahtung ist also nicht erprobt.
