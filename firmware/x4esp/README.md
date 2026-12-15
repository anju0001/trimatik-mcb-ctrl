# X4-Board-Firmware (Grundgerüst, Stand 9.12.2026)

ESP32-S3-DevKitC-1-Klon (N16R8) auf dem X4-Board v2.3 (`../../hardware/x4_pcb`). Grundlagen:
`../../hardware/schaltplan/esp32_x3_schaltplan.md` (Pflichtregeln aus der Hardware) und `../../BUSPROTOKOLL.md`.

**Grundsatz: im Zweifel Bypass.** Standard nach dem Flashen ist **nur mitlesen** (Steuerungslevel 0).

## Bauen und Flashen
- `pio run` (PlatformIO, Arduino-Core 3.3 / IDF 5.5). `include/secrets.h` aus `secrets.h.example` anlegen (nicht im Git).
- Erstes Flashen über den **UART-USB-Anschluss** des DevKit, Board dabei nicht in der Regelung.
  Den nativen USB-Anschluss nie stecken (IO19/20 = Rücklesen/1-Wire).
- Danach OTA: `X4_OTA_PASSWORD=… pio run -e ota -t upload` (OTA schaltet vorher in den Bypass).

## Aufbau
| Datei | Aufgabe |
|---|---|
| `config.h` | Pins, Zeitkonstanten |
| `hw.*` | Eingänge ohne Pull, 595-Kette latchen = Watchdog-Kick + Rücklesen (IO19), Relais-PWM (Anzug 100 % / Halten einstellbar), Echo-Flanken IO48, LED-Leitungen |
| `matrix.*` | Zeilen-Interrupts, Spalten 0,6 ms nach der Flanke abtasten, zwei gleiche Bursts -> Panelwerte S1–S6 + Pumpen |
| `bus.*` | UART1 (CPU) / UART2 (Uhr), Parser, Zwischenspeicher der Uhr-Antworten und CPU-Meldungen; im ESP-Betrieb sofort antworten und an die Uhr weiterreichen |
| `control.*` | Betriebsarten Start -> Bypass -> Übernahme vorbereiten -> ESP aktiv / JP1 gezogen / gesperrt; Steuerungslevel; Sollwerte; Hinweise bei Bedienung am Original; Prüfungen |
| `prog.*` | Zeitprogramme der 4 Kanäle, NTP |
| `learn.*` | Programme der Schaltuhr aus ihrem Kanalbyte lernen |
| `notice.*` | Meldungen (Hinweis/Fehler) für „!“ am Display und Web |
| `texts.*` | Klartexte für Schalterstellungen, Kanäle, Pumpen |
| `net.*` | WLAN, OTA, vorläufige Debug-Web-Schnittstelle |
| `log.*` | Ringpuffer (400 Zeilen), abrufbar über `/log` |

## Ablauf und Sicherheitsprüfungen
- Nach dem Start ≥ 10 s Bypass. Übernahme nur bei Steuerungslevel 1–3, das Panel gelesen wurde, 0F 7F und 0F 45
  der Uhr bekannt sind und keine Störung blinkt.
- Vorbereiten: 595 mit den Panelwerten latchen (/OE frei), dann Relais 3–40 ms nach einem Matrix-Burst und in einer
  Buspause anziehen. Danach **Prüfimpuls**: TX-Invertierung von UART1 für ≈ 40 µs aus -> Low auf A zur CPU. Kommt er an
  IO48 (R79/R80, CPU-Seite von K5) an, hat K5 umgeschaltet; erst dann antwortet der ESP. Die CPU ignoriert den Impuls
  (8051-UART verwirft Startbits, die in der Bitmitte wieder HIGH sind). Fehlt er: **JP1 gezogen** (oder K5 defekt) ->
  Zustand „Bypass (JP1 gezogen?)“, Neuversuch jede Minute, also JP1 wieder stecken = Übernahme ohne weiteres Zutun.
  Im Betrieb alle 10 s derselbe Impuls (JP1 im Betrieb gezogen -> Bypass).
  Warum kein Vergleich der Antworten: Bei gezogenem JP1 kommt die Uhrantwort über NC gleichzeitig und mit demselben
  Inhalt an IO48 an – eine Flanken- oder Bytekontrolle der Antworten würde fälschlich bestehen.
- Zurück in den Bypass (Relais aus, kein Kick mehr -> U6 sperrt nach ≈ 0,47 s) bei: fehlendem Prüfimpuls, 3 × Rücklesefehler
  der 595-Kette, unerklärtem Störungsblinken, keine Matrix-Bursts, hängendem Task, OTA. Nach 5 Fehlern bzw. 3 Fehler-Resets
  hintereinander gesperrt bis `entsperren`.
- Vorrang: Steuert der ESP einen Teil (Schalter bzw. Kanäle), gelten seine Werte; Bedienungen am Original erzeugen nur einen Hinweis (siehe unten).

## Entscheidungen Bedienung (9.12.2026)
- **Steuerungslevel** (`control::Level`), einstellbar über die Web-UI **und** ein Einstellungsmenü am Display
  (Zahnrad/Werkzeug-Symbol in einer Ecke):
  | Level | Schalter (S1–S6, Pumpen) | Kanäle/Programme |
  |---|---|---|
  | 0 nur mitlesen (Standard) | Panel | Schaltuhr |
  | 1 Vollsteuerung | ESP | ESP-Programme |
  | 2 nur Kanäle (Schaltuhr-Ersatz) | Panel | ESP-Programme |
  | 3 nur Schalter | ESP | Schaltuhr |
- **Steuert der ESP einen Teil, hat er Vorrang.** Bedienungen am Panel (Knöpfe, Pumpenschalter) bzw. an der Schaltuhr
  (Kanäle, Programme) für diesen Teil werden ignoriert und erzeugen einen **Hinweis**. Programmieren der Uhr selbst
  erzeugt keinen Busverkehr; erkannt wird die Änderung ihres Kanalbytes. Die Uhr soll deshalb keine Programme tragen.
- **Meldungen** (`notice.*`, 24 Einträge): Hinweise und Fehler. Display: **„!“ in einer Ecke** (rot bei Fehlern), Antippen
  öffnet das Popup mit Klartext; Quittieren. Web: `/meldungen`.
- **Display (Touch) zeigt an und schaltet.** Schaltfunktionen gesperrt: **Schloss** in einer Ecke, durch längeres Drücken
  freischalten. GUI-Gestaltung und Ruheanzeige noch offen.
- **Web-UI:** nur im Heimnetz, offen (ohne Anmeldung). Inhalt noch offen.
- **Vorgemerkt:** MQTT / Home Assistant, aber nur im Loggerbetrieb (Steuerungslevel 0 = nur mitlesen).
  Steuern weiterhin nur über Web-UI und Display.
  - **Programmeditor:** Wochenplan je Kanal (7 Zeilen mit Balken, Zeiträume ziehen/eintippen), Tagesauswahl 7 Tasten +
    Abkürzungen (alle, Mo–Fr, Sa+So); im Originalmodus nur, was die Uhr kann.
  - **Uhr-Ansicht als Status**: gezeichnete Schaltuhr (eigene schematische Zeichnung, kein Foto/Logo),
    LC-Display zeigt, was die echte Uhr zeigt (1F 3A, Messwerte), aktive Kanäle leuchten -> wer die Heizung kennt, sieht
    sofort die Einstellung. Keine Programmierung über das Uhrbild (Idee verworfen: umständlich, passt nicht zum erweiterten Modus).
  - **Ganzes Bedienfeld als Status**: Schaltuhr + Drehknöpfe S1–S6 (Zeiger auf der Stellung, die die
    CPU sieht) + Pumpenschalter + LEDs grün/rot (live, inkl. Störungsblinken) als eigene SVG-Zeichnung.
    Vorlage: eigene Fotos (geplant unter doku/panel/: Panel frontal mit Maßstab, Knöpfe nah, Uhr in mehreren
    Anzeigezuständen, LEDs an/aus) und die Zeichnung in der Betriebsanleitung.
- **Programme** (`prog.*`): 4 Kanäle × 7 Tage × **10 Zeiträume** (Tage beliebig kombinierbar, z. B. Mo+Di; mehr als die Uhr), Standard wie Uhr ab Werk (täglich 6–22 Uhr), Uhrzeit per NTP
  (MEZ/MESZ). Rückfall ohne gültige Uhrzeit: Kanalbyte der Schaltuhr. Handvorgabe eines Kanals gilt bis zum nächsten
  Schaltpunkt seines Programms.
- **Programmmodus**, Einstellung `progmodus`:
  - **Original** (Standard): bildet die Schaltuhr genau ab – max. 4 Zeiträume je Tag und Kanal, Eingabe für einen
    einzelnen Tag oder die ganze Woche, Zeiträume innerhalb 0–24 Uhr.
  - **Erweitert**: alle Freiheiten – bis zu 10 Zeiträume, beliebige Tagesgruppen (Mo+Di, Mi+Fr …), auch über Mitternacht.
  - Wechsel Erweitert -> Original nur, wenn alle Programme ins Uhrmodell passen; sonst Ablehnung mit Liste (Kanal/Tag),
    nie stilles Kürzen.
- **Uhrprogramme lernen** (`learn.*`): Der ESP beobachtet das Kanalbyte der Uhr (0F 45, ≈ alle 1,7 s)
  in jedem Level und rekonstruiert daraus je Wochentag die Zeiträume (≈ 2 s genau). Ein Tag zählt nur bei lückenloser
  Beobachtung 0:00–24:00 mit NTP-Zeit -> nach dem Einbau **gut 7 Tage** bis komplett. > 4 Zeiträume = „unklar“
  (Handbedienung?), Abweichung zur Vorwoche = Hinweis. Fertig -> Hinweis, **Übernehmen nur auf Anforderung**.
  Wer nicht warten will, trägt die Programme von Hand ein (`/set?prog=…`, später Web-UI/Display).
  Die Uhr kennt je Zeitraum nur AN und AUS innerhalb 0–24 Uhr: kein Zeitraum über Mitternacht,
  das Lernmodell (max. 4 Zeiträume je Tag und Kanal) passt also genau.
  Programmiert wird an der Uhr je Kanal entweder ein einzelner Tag oder die ganze Woche (keine Tagesgruppen wie Mo+Di).
  Der ESP speichert 7 Einzeltage: jedes Uhrprogramm passt; seine Eingabe bietet „ein Tag“, „alle Tage“ und zusätzlich Gruppen.
- **ESP-Sollwerte der Schalter** werden dauerhaft gespeichert; bei der ersten Übernahme mit der Panelstellung belegt.
- Die Schaltuhr bleibt am Bus: Anzeige der Messwerte, Codierebene (0F 7F, 0F 64–67 weiter von ihr, Hinweis beim Öffnen).

## Debug-Web-Schnittstelle (vorläufig, ohne Anmeldung – nur im eigenen Netz)
- `/status.json`: Betriebsart, Steuerungslevel, Panel, was die CPU sieht (mit Klartext), ESP-Sollwerte, Kanalquelle,
  Uhrzeit, Uhr-/CPU-Werte, LEDs, Buszähler, Anzahl offener Meldungen
- `/meldungen` (Liste, neueste zuerst), `/meldungen?quittieren=<id>` (0 = alle)
- `/log?seit=N`: Logzeilen nach Nummer N (Header `X-Log-Last`)
- `/set?steuerung=0..3`, `halten=60`, `bypass=1`, `entsperren=1`, `s1..s6=<Code>`, `pumpen=<hex>`,
  `kanal_maske=<hex>&kanal=<hex>`, `frei=kanal` (409, wenn der Teil nicht vom ESP gesteuert wird)
- `/set?prog=<0..3>&tage=12345&zeiten=05:30-07:00,17:00-21:00` (Kanal 0 HK A, 1 HK B, 2 WW, 3 Zirk.; Tage 1 = Mo … 7 = So;
  max. 10 Zeiträume je Tag, Tage beliebig kombinierbar, leer = aus)
- `/set?progmodus=original|erweitert`
- `/lernen`: Programmmodus, Lernstand je Tag, gelernte und aktuelle ESP-Programme; `/set?lernen=uebernehmen|zuruecksetzen`

## Offen (Prototyp an der Dummy-Regelung)
- Prüfimpuls am Oszi ansehen (A an J1-10, IO48), CPU darf nicht reagieren.
- Antwortlatenz: Selbstmessung prüfen (Soll ≤ 0,6 ms nach dem Stoppbit), auch unter WLAN-Last; notfalls eigener UART-ISR.
- Bitlage beim Rücklesen der 595-Kette (SPI-Mode), Treiberstärke IO11/12.
- Schwelle Störungsblinken (LED-Flanken stehen mit Zeit im Log). Blinken mit Erklärung (S4-Diagnose, Fehlercode 3F 2F)
  lässt den ESP aktiv (Hinweis), nur unerklärtes Blinken -> Bypass. Fehlercode der Regelung -> Fehlermeldung.
- Annahme der Antworten: `bus.angenommen/ignoriert` (Abstand nach 0F 7F, Schwelle 38 ms) am Oszi bestätigen.
- **Antwortzeit misst die Firmware selbst** (dauerhaft): Startbit an IO16 + 11 Bit = Ende Stoppbit, erste Flanke an IO48 =
  eigenes Startbit; `/status.json` -> `bus.antwortzeit_us` (min/mittel/max, über 600 µs -> Hinweis). Prüfimpuls:
  `bus.pruefimpuls_auffaellig` zählt Rahmenfehler/unbekannte CPU-Telegramme bis 200 ms danach. Oszi nur noch zur Bestätigung.
- Relais-Halten (Klopftest, `halten` senken bis zum Abfall, ×2).
- Codierung: lesen/sichern; Expertenmodus zum Schreiben (BUSPROTOKOLL.md) fehlt noch.
- **Display und Web-UI:** Inhalte und Bedienung noch zu klären; DS18B20 (IO20) noch nicht eingebunden.
