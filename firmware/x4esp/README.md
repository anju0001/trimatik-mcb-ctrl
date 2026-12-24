# X4-Board-Firmware (Version 1.4.2, Stand 24.12.2026)

ESP32-S3-DevKitC-1-Klon (N16R8) auf dem X4-Board v2.3 (`../../hardware/x4_pcb`). Grundlagen:
`../../hardware/schaltplan/esp32_x3_schaltplan.md` (Pflichtregeln aus der Hardware) und `../../BUSPROTOKOLL.md`.

**Grundsatz: im Zweifel Bypass.** Standard nach dem Flashen ist **nur mitlesen** (Steuerungslevel 0).

## Bauen und Flashen
- `pio run` (PlatformIO mit fester Version `espressif32@8.0.0`, Arduino-Core 3.3 / IDF 5.5). `include/secrets.h` aus `secrets.h.example` anlegen (nicht im Git).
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
| `prog.*`, `zeitplan.h` | Zeitprogramme der 4 Kanäle, abweichende Einstellwerte, NTP |
| `learn.*` | Programme der Schaltuhr aus ihrem Kanalbyte lernen |
| `notice.*` | Meldungen (Hinweis/Fehler) für „!“ am Display und Web |
| `texts.*` | Klartexte für Schalterstellungen, Kanäle, Pumpen |
| `net.*` | WLAN, OTA, Webserver (Web-UI und Abrufe) |
| `codier.*` | Codierung anzeigen, sichern, im Expertenmodus ändern |
| `api.*` | Lese-API `/api/v1/status` |
| `mqtt.*`, `mqtt_paket.h`, `mqtt_ha.h` | MQTT-Sender, Nachrichten, Geräte-Erkennung für Home Assistant |
| `hist.*` | Verlauf im RAM, Archiv im Flash |
| `update.*` | Signiertes Update über die Webseite |
| `temp.*` | DS18B20 für Vor- und Rücklauf (IO20), neue Fühler werden jede Minute gesucht |
| `rtc.*` | RTC DS3231 am Erweiterungsanschluss J3 (I2C 0x68), selbst erkannt |
| `speicher.*`, `buszeit.h` | Einstellungen verzögert in den Flash schreiben, Zeitgrenzen am Bus |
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
- **Antwortfrist:** Käme eine Antwort später als 600 µs nach dem Ende des Stoppbits, bleibt sie aus (`ueber_600` und `verworfen` in `/status.json`, Meldung höchstens
  stündlich). Angenommen werden Antworten belegt bis ≈ 0,58 ms; ohne Antwort kommt die Regelung mindestens 25 s aus.
- **Einstellungen speichern** (`speicher.*`): Flash-Schreiben hält beide Kerne an. Darum kommt jede Änderung in eine Warteschlange und wird erst 100 bis 500 ms nach
  dem letzten Byte geschrieben, in der langen Pause nach jedem Telegramm; die Reihenfolge bleibt. Sie gilt sofort, übersteht einen Stromausfall aber erst nach etwa
  2 s (höchstens rund 5 s). Test: `test_host/run_speicher.sh`.
- Vorrang: Steuert der ESP einen Teil (Schalter bzw. Kanäle), gelten seine Werte; Bedienungen am Original erzeugen nur einen Hinweis (siehe unten).

## Entscheidungen Bedienung (9.12.2026)
- **Umschalten auf ESP-Einstellwerte** (Level 0/2 -> 1/3): Der ESP beginnt mit den jetzigen Stellungen am Panel (`uebernahme.h`). Ist das Panel nicht lesbar
  oder auf Diagnose, bleiben die gespeicherten Sollwerte, mit Meldung. Gibt es noch keine, wartet die erste Übernahme, bis S4 normal steht; steuert der ESP schon die Kanäle, wird nicht umgestellt. Zeitprogramme sind nicht lesbar, nur lernbar.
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
- **Display bildet die Knöpfe und die Schaltuhr nicht nach** (Entscheidung 18.12.2026): Die echten sind direkt daneben. Es bekommt eine
  eigene Oberfläche; das gezeichnete Bedienfeld und seine Touch-Leiste gibt es nur auf der Webseite.
- **Display (Touch) zeigt an und schaltet.** Schaltfunktionen gesperrt: **Schloss** in einer Ecke, durch längeres Drücken
  freischalten. GUI-Gestaltung und Ruheanzeige noch offen.
- **Web-UI:** nur im Heimnetz, offen (ohne Anmeldung), siehe unten.
- **MQTT / Home Assistant** in jeder Betriebsart (Entscheidung 20.12.2026), nur senden, siehe [unten](#mqtt-und-home-assistant).
  Steuern weiterhin nur über Web-UI und Display.
  - **Programmeditor:** Wochenplan je Kanal (7 Zeilen mit Balken, Zeiträume ziehen/eintippen), Tagesauswahl 7 Tasten +
    Abkürzungen (alle, Mo–Fr, Sa+So); im Originalmodus nur, was die Uhr kann.
  - **Uhr-Ansicht als Status**: gezeichnete Schaltuhr (eigene schematische Zeichnung, kein Foto/Logo),
    LC-Display zeigt, was die echte Uhr zeigt (1F 3A, Messwerte), aktive Kanäle leuchten -> wer die Heizung kennt, sieht
    sofort die Einstellung. **Bedienbar wie das Original** (18.12.2026, ersetzt
    „keine Programmierung über das Uhrbild“): bis 4 Zeiträume; was die Uhr nicht kann, nur im Programmeditor.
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
  - **Erweitert**: alle Freiheiten – bis zu 10 Zeiträume, beliebige Tagesgruppen (Mo+Di, Mi+Fr …), auch über Mitternacht
    (Sa 22:00–06:00 endet am Sonntag früh).
  - Wechsel Erweitert -> Original nur, wenn alle Programme ins Uhrmodell passen; sonst Ablehnung mit Liste (Kanal/Tag),
    nie stilles Kürzen.
- **Abweichende Einstellwerte** (`zeitplan.h`, Seite „Programme“, noch nicht am Board erprobt): bis zu 8 Einträge, je einer legt für Tage und Zeitraum einen anderen Wert auf
  S1, S2 oder S3, z. B. Sa 10:00–14:00 Warmwasser 60 °C. Der Einstellwert wird nie überschrieben und gilt danach wieder, ebenso ohne gültige
  Uhrzeit. Wirkt nur, wenn der ESP die Schalter steuert (Level 1 oder 3), im Bypass gilt der Knopf am Panel. Überschneidungen beim selben
  Einstellwert werden abgelehnt. Unabhängig vom Programmmodus. Das Warmwasserprogramm muss in dieser Zeit ein sein (die Seite warnt sonst), außer bei
  Codierung 12:01. Gespeichert ist die Knopfstellung (0–15), nicht die Temperatur: Mit Codierung 23:01 bedeutet dieselbe Stellung 20 °C mehr.
- **Warmwasser jetzt aufheizen** (`wwjetzt.h`, Knopf auf der Übersicht, noch nicht am Board erprobt): Die Regelung sieht so lange S4 = nur Warmwasser
  (Heizung Abschalt mit Frostschutz), Kanal WW ein und HK A/B aus; die Zirkulation bleibt. Ziel ist S3. Geht in jedem Level, in dem der ESP
  steuert, auch wenn Knöpfe oder Kanäle sonst vom Original kommen. Lädt die Regelung nicht gleich, bekommt sie S3 bis zu 2 min um 6 K höher gezeigt, damit sie auch knapp
  unter dem Sollwert beginnt. Ende: S3 erreicht, Regelung 1 min fertig, 10 min ohne Beginn, nach 2 h, Abbrechen, WW von Hand aus, S3 aus, Diagnose
  oder Bypass. Nichts davon wird gespeichert. Ohne bekannte Codierung (Skala von S3) entfällt der Temperaturvergleich.
- **Uhrprogramme lernen** (`learn.*`, `lernlogik.h`): Der ESP beobachtet das Kanalbyte der Uhr (0F 45, ≈ alle 1,7 s) in jedem Level und
  merkt sich je Wochentag, wann welcher Kanal ein ist (Schritte von 5 min). Teilwissen bleibt über Neustarts erhalten, Lücken bis 1 h zählen als
  gesehen, wenn die Uhr davor und danach gleich stand. Ein ganz gesehener Tag ist gelernt (alle: etwa 7 Tage). > 4 Zeiträume = „unklar“
  (Handbedienung?), Abweichung zur Vorwoche = Hinweis. Solange die Schaltuhr gilt, gehen gelernte Tage von selbst in die ESP-Programme, bis
  jemand sie von Hand ändert. Das Bedienfeld zeigt beim Mitlesen nur Gesehenes. Test: `test_host/run_learn.sh`.
  Die Uhr kennt je Zeitraum nur AN und AUS innerhalb 0–24 Uhr: kein Zeitraum über Mitternacht,
  das Lernmodell (max. 4 Zeiträume je Tag und Kanal) passt also genau.
  Programmiert wird an der Uhr je Kanal entweder ein einzelner Tag oder die ganze Woche (keine Tagesgruppen wie Mo+Di).
  Der ESP speichert 7 Einzeltage: jedes Uhrprogramm passt; seine Eingabe bietet „ein Tag“, „alle Tage“ und zusätzlich Gruppen.
- **ESP-Sollwerte der Schalter** werden dauerhaft gespeichert; bei der ersten Übernahme mit der Panelstellung belegt.
- Die Schaltuhr bleibt am Bus: Anzeige der Messwerte, Codierebene (0F 7F, 0F 64–67 weiter von ihr, Hinweis beim Öffnen).

## Web-UI (`web/`)
- Eine Seite (≈ 27 kB gepackt, ohne fremde Quellen) unter `/`: Übersicht mit Bedienfeld, Programme, Verlauf, Meldungen,
  Einstellungen, Codierung, Buslog. Quellen `index.html`, `app.css`, `app.js`, `bedienfeld.*`; `build_web.py` packt sie vor jedem
  `pio run` nach `include/web_ui.h`.
- Der Webserver läuft in einem **eigenen Task** (Kern 0): Ein langsamer Client darf den Watchdog-Kick der Hauptschleife nicht
  aufhalten. Zustand nur unter `control::Guard` lesen/ändern, nie während des Sendens.
- **Verlauf** (`hist.*`): 24 h (2 min) und 7 Tage (15 min) im RAM, dazu ein Archiv im Flash (Datenpartition `spiffs`, 3,4 MB, 16 Byte alle
  2 min, 5 bis 10 Monate). Nach Neustart oder Update füllt der ESP die Diagramme daraus, sobald die Uhrzeit bekannt ist (RTC oder NTP).
  Flash-Schreiben hält beide Kerne an (Antwortfenster ≈ 1 ms): darum nur 16 Byte in einer Buspause, gelöscht wird nur auf Vorrat, solange der ESP
  nicht steuert. Export als CSV auf der Seite; Rohdaten: `/verlauf_roh?ab=0&n=16` (Sektoren zu 4 kB). Test: `test_host/run_hist.sh`.
- **Neue Versionen** stehen unter [Releases](https://github.com/anju0001/trimatik-mcb-ctrl/releases): die `.x4fw` für den Upload über die Webseite, das
  `-usb.bin` für das erste Flashen per USB (Adresse 0x0, löscht gespeicherte Einstellungen). Das Board sucht nicht selbst nach Updates.
- **Update über die Webseite** (`update.*`): Einstellungen → Firmware, Expertenpasswort, signierte Datei `.x4fw` (ECDSA P-256). Erstellen:
  `pio run -e release`, dann `tools/signiere.py datei .pio/build/release/firmware.bin trimatik.x4fw --schluessel <privater Schlüssel>`. Das
  Programm lehnt Dateien mit Zugangsdaten ab. Vor dem Installieren zeigt die Seite, was sich mit der Original-Regelung ändert; danach gilt die
  Probezeit. Die privaten Schlüssel gehören nie in eine öffentliche Fassung.
  **Eigene Firmware** geht ohne Signatur per USB oder OTA, auf eigene Verantwortung; die Webseite nimmt nur signierte Dateien an. Wer sie dafür nutzen will: mit `tools/signiere.py schluessel` zwei eigene Schlüssel anlegen, mit `tools/signiere.py oeffentlich <a.pem> <b.pem>`
  `src/update_key.h` erzeugen und das Board einmal per USB oder OTA damit flashen; danach nimmt es die eigenen signierten Dateien an. Test: `test_host/run_update.sh`.
- **Bedienfeld bedienen** (`bedienung.js`): Linksklick dreht S1–S6 nach links, Rechtsklick nach rechts, Tastatur: Pfeile.
  **Touch:** Antippen wählt nur aus, eingestellt wird mit − / + in der Leiste darunter (auch Ein, Aus, Zeitraum 1–4, Fertig), so
  verstellt ein Fehltipp nichts. Gesendet wird erst 0,9 s nach dem letzten Klick, S4-Diagnose nur im Expertenmodus. Nur, wenn der ESP die Schalter steuert.
- **Schaltuhr bedienen** nach Betriebsanleitung S. 12–15: Eine angeklickte Taste bleibt gedrückt (erneut klicken oder 6 s warten =
  loslassen und speichern), am Drehknopf ändern. Rot + Blau zusammen („+“ oder Rechtsklick) -> Zeitraum 1–4 mit dem Drehknopf, die
  Balken im LCD zeigen seine Nummer. `--:--` bei Ein und Aus löscht ihn. „1-7“ wählt den Tag oder alle. Tage mit mehr als
  4 Zeiträumen oder über Mitternacht werden nur angezeigt, ändern im Programmeditor; ein Hinweis auf Übersicht und Programmseite nennt sie. Uhrzeit stellen geht noch nicht.
- **Codierung** (`codier.*`): anzeigen und im ESP sichern (die erste vollständige automatisch). Die CPU sendet sie nur beim Einschalten.
- **Schornsteinfeger-Prüfschalter (S3 im Schaltplan):** rein in Hardware, weder über X4 noch über den Bus; der ESP kann ihn nicht stören,
  nicht auslösen und nicht erkennen. `1F 25` zeigt dann nur, was die CPU will, nicht was läuft. Einzelheiten in NOTES.md.
- **S4-Diagnose 1–10** (`control::endDiagnose`): nur mit Token des Expertenmodus, nie im NVS. Am Ende des Expertenmodus (auch 10 min nach
  der letzten Verstellung oder nach einem Neustart) gilt wieder die Stellung davor.
- **Expertenmodus**: Codierung ändern nach Passwort (gesalzener Hash im NVS, 10 min gültig, 5 Fehlversuche -> 5 min Sperre). Vergessen:
  Board stromlos machen, danach 10 min lang neu setzbar. Nur Werte der Codiertabelle, Codes ohne Beschreibung gesperrt, Ablauf in
  `codier.h`. Endgültig bestätigt erst, wenn die Regelung beim Einschalten dieselben Bytes sendet. Die Seite ist unverschlüsselt
  (HTTP): Das Passwort ist im Heimnetz mitlesbar, also kein anderswo benutztes nehmen.
- Logiktests am PC: `g++ -std=c++17 -Wall -Wextra -Isrc test_host/test.cpp -o /tmp/t && /tmp/t` (Blinken, gestörte Bytes, RTC, Mitternacht).
- Testen ohne Board: `node web/test_ui.mjs <bildordner>` (Chrome headless gegen `web/mock_server.py`).
- Zusätzliche Abrufe: `/verlauf?bereich=24h|7d`, `/codierung`, POST `/codierung` mit `sichern=1` oder `loeschen=1` (Stand und Sicherung vergessen, vor dem Umzug an eine
  andere Regelung; danach Board ausschalten), POST `/experte`, POST `/codieren`.

## Lese-API
`GET http://<board>/api/v1/status` liefert fertig umgerechnete Werte als JSON, nur lesend, ohne Anmeldung, nur aus dem Heimnetz. In v1 kommen höchstens
Felder dazu, keines wird umbenannt oder entfernt. `null` = unbekannt (kein Fühler, kein Mischerkreis, Bus still, S4-Diagnose).

| Feld | Inhalt |
|---|---|
| `version`, `zeit`, `laufzeit_s` | Firmware, Unixzeit (UTC), Sekunden seit dem Start |
| `betrieb` | `modus`, `steuerung` (Text), `esp_steuert` |
| `temperaturen` | `aussen`, `kessel`, `warmwasser`, `mischer` (Vorlauf des Mischerkreises) von der Regelung; `vorlauf`, `ruecklauf` von den eigenen Fühlern des Boards (extern); in °C |
| `relais` | `brenner`, `heizkreispumpe`, `mischerkreispumpe`, `speicherladepumpe`, `zirkulationspumpe`, `mischer_auf`, `mischer_zu` |
| `zeitprogramm` | `heizkreis`, `mischerkreis`, `warmwasser`, `zirkulation`: gerade eingeschaltet? |
| `einstellungen` | `raum_normal_k`, `raum_reduziert_k`, `warmwasser_ein`, `warmwasser_soll`, `programm`, `neigung`, `niveau` |
| `stoerung`, `meldungen_offen`, `bus_ok` | `aktiv` und Fehlercode der Regelung, offene Meldungen, Regelung sendet |

`GET /api/v1/verlauf?bereich=24h|7d`: Mittelwerte alle 2 bzw. 15 min, älteste zuerst; `alter_s` = Alter der letzten Zeile. Alle 10 s abfragen genügt, der Webserver
bedient nur eine Anfrage zur Zeit. Beispiel Home Assistant: `rest`-Sensor mit `value_template: "{{ value_json.temperaturen.kessel }}"`.
Test: `test_host/run_api.sh`.

## MQTT und Home Assistant
Ab Werk aus. Erprobt am Board mit einem Test-Broker, nur mitlesend (Version 1.3.0, eine Stunde mit Ausfällen). **Noch nicht erprobt:** mit einem echten Home
Assistant und bei steuerndem ESP.
- **Einrichten:** In Home Assistant die MQTT-Integration mit einem Broker (z. B. Mosquitto) einrichten und einen eigenen Zugang nur für das Board
  anlegen. Dann Einstellungen → Home Assistant (MQTT): Adresse, Port (1883), Anmeldename, Passwort. Das Gerät „Trimatik“ erscheint von selbst.
- **Nur senden:** Das Board abonniert nichts und verwirft alles Empfangene. Über MQTT lässt sich die Heizung nicht verstellen.
- **In jeder Betriebsart**, auch wenn der ESP steuert; nur während eines Updates meldet er sich ab. Noch offen: Dauerlauf im Steuerbetrieb mit
  Broker-Ausfall und WLAN-Abbruch (Busfehler, `ueber_600`, `heap_min`).
- **Nur im Heimnetz:** unverschlüsselt (für TLS fehlt der Speicher), darum nur zu privaten Adressen. Das gespeicherte Passwort geht nie an einen
  anderen Broker, dafür ist es neu einzugeben.

| Thema | Inhalt |
|---|---|
| `trimatik/<id>/status` | dasselbe JSON wie `/api/v1/status`; alle 30 s und binnen 1 s, wenn Betriebsart, Brenner, Pumpen, Zeitprogramm oder Störung wechseln |
| `trimatik/<id>/online` | `online` / `offline`, behalten; fällt das Board aus, setzt der Broker nach 90 s `offline` |
| `homeassistant/…/trimatik_<id>/…/config` | Erkennung, behalten. Mischerkreis, Vor- und Rücklauf erst, wenn es dort einen Wert gibt |

`<id>` = letzte 6 Stellen der MAC-Adresse. Der Sender läuft als eigener Task auf Kern 0 mit niedriger Priorität (erst, wenn MQTT eingeschaltet ist) und schreibt
nur beim Speichern der Einstellungen in den Flash, immer in einer Buspause. `sperre_max_us` in `/status.json`: längste Wartezeit der Hauptschleife auf `control::Guard`. `GET /mqtt` zeigt Zustand und freien Stapel. Nach dem Ausschalten bleibt das Gerät in Home Assistant als „nicht verfügbar“
stehen und lässt sich dort löschen. Test: `test_host/run_mqtt.sh`.

## WLAN und Update-Rückfall (`wlan.*`, `freigabe.*`)
- Netze liegen im NVS (höchstens 4, das erste hat Vorrang). `secrets.h` zählt nur beim allerersten Start. Verwalten: Einstellungen -> WLAN.
- **Wechsel:** Das neue Netz wird probiert (40 s, mit DHCP 75 s) und erst behalten, wenn binnen 10 min jemand die Webseite darüber öffnet. Das gilt auch für Netze aus
  der Einrichtung.
- **Einrichtungs-WLAN „Trimatik-Einrichtung“** (offen, ohne Passwort): nach 3 min ohne Netz, ohne gespeichertes Netz sofort, oder per Knopf
  10 min. Seite http://192.168.4.1, dort geht nur das WLAN, nicht die Heizung. OTA geht auch darüber.
- **Nach jedem OTA-Update die Webseite zwischen 3 und 12 min nach dem Start über das WLAN öffnen** (oder offen lassen), sonst startet wieder die alte Version, ebenso nach einem
  Absturz oder Stromausfall davor. Bis dahin bleibt der Bypass, und das Board nimmt kein
  weiteres Update an. Stand: `/status.json` -> `system.update`.
- **Version:** Nummer in `VERSION` (von Hand hochzählen), beim Bauen kommt der Git-Stand dazu, `*` = mit nicht eingecheckten Änderungen gebaut. Zu sehen unter
  Einstellungen -> Technik und in `/status.json` -> `system.version`.
- Test der Abläufe mit nachgebildetem Funk: `test_host/run_wlan.sh`.

## Debug-Web-Schnittstelle (vorläufig, ohne Anmeldung – nur im eigenen Netz)
- `/status.json`: Betriebsart, Steuerungslevel, Panel, was die CPU sieht (mit Klartext), ESP-Sollwerte, Kanalquelle,
  Uhrzeit, Uhr-/CPU-Werte, LEDs, Buszähler, Anzahl offener Meldungen, `system`: Build-Kennung (Anfang der SHA-256 der ELF-Datei),
  Reset-Grund, Fehler-Resets, Hänger, größter Kick-Abstand bei angezogenen Relais, Heap
- **Alles, was etwas ändert, geht nur per POST** (Parameter im Formularteil) und nur von der eigenen Seite (Host = IP-Adresse oder
  trimatik-x4, Origin passend), z. B. `curl -d s1=8 http://<ip>/set`. Das ist keine Anmeldung: Wer im Netz ist, kann weiterhin verstellen.
- `/meldungen` (Liste, neueste zuerst), `/meldungen?quittieren=<id>` (0 = alle), `/meldungen?loeschen=<id>` (nur quittierte,
  0 = alle quittierten)
- `/log?seit=N`: Logzeilen nach Nummer N (Header `X-Log-Last`)
- `/set?steuerung=0..3`, `halten=55..100`, `bypass=1`, `entsperren=1`, `s1..s6=<Code>`, `pumpen=<hex>`,
  `kanal_maske=<hex>&kanal=<hex>`, `frei=kanal` (409, wenn der Teil nicht vom ESP gesteuert wird)
- `/set?prog=<0..3>&tage=12345&zeiten=05:30-07:00,17:00-21:00` (Kanal 0 HK A, 1 HK B, 2 WW, 3 Zirk.; Tage 1 = Mo … 7 = So;
  max. 10 Zeiträume je Tag, Tage beliebig kombinierbar, leer = aus)
- `/set?sonder=1,3,15,6,10:00-14:00;…`: abweichende Einstellwerte, immer die ganze Liste: an (0/1), Schalter 1–3, Stellung 0–15, Tage, Zeitraum; leer = keine.
  `esp_soll.zeit` in `/status.json` nennt die jetzt geltenden, `/lernen` die Liste
- `/set?warmwasser=jetzt|aus`: Warmwasser sofort aufheizen bzw. abbrechen; `warmwasser_jetzt` in `/status.json` nennt Zustand und Ziel (Stellung von S3)
- `/set?progmodus=original|erweitert`
- `/lernen`: Programmmodus, Lernstand je Tag, gelernte und aktuelle ESP-Programme; `/set?lernen=uebernehmen|zuruecksetzen`

## Offen
- **Internet-Schalter, Uhrzeit von Hand:** siehe `UPDATE_KONZEPT.md`.
- **Web-UI auf dem Board** (geflasht 18.12.2026, Lasttest ohne Busfehler, NOTES.md). Noch prüfen: Codierung nach Aus/Ein der Regelung,
  Verlauf, Bedienung am echten Handy. Ein langsamer Client blockiert andere Abrufe der Seite (nicht den Bus).
- Codierebene an der Uhr im ESP-Betrieb: geht jetzt in den Bypass, solange sie offen ist und 30 s danach. Am Board prüfen.
- **RTC unter „Technik“** (Uhrzeit des Chips, Abweichung beim letzten Nachstellen, Batterie): am Board prüfen. Der DS3231 misst die Spannung nicht, die
  Aussage zur Batterie stammt vom Oszillator-Stopp-Flag nach dem Einschalten (Reset-Grund 1), sonst gilt die letzte gespeicherte.
- **Erweiterungsanschluss J3** (`../../hardware/x4_pcb/ERWEITERUNG_J3.md`): unter „Technik“ alle gefundenen I2C-Adressen mit Namen anzeigen,
  soweit bekannt. I2C dann gemeinsam für Touch, RTC und weitere Teile verwalten (ein Zugriff zur Zeit, Zeitlimit, nie in der Hauptschleife).
- RTC am J3-Kabel: geprüft (18.12.2026, NOTES.md). Offen: Start ganz ohne WLAN, Verhalten mit angeschlossenem Display am selben I2C.
- Prüfimpuls am Oszi ansehen (A an J1-10, IO48), CPU darf nicht reagieren.
- Antwortlatenz: Selbstmessung prüfen (Soll ≤ 0,6 ms nach dem Stoppbit), auch unter WLAN-Last; notfalls eigener UART-ISR.
- Bitlage beim Rücklesen der 595-Kette (SPI-Mode), Treiberstärke IO11/12.
- Störungsblinken: Takt 1,7 s gemessen (NOTES.md). Blinken mit Erklärung (S4-Diagnose, Fehlercode 3F 2F)
  lässt den ESP aktiv (Hinweis), nur unerklärtes Blinken -> Bypass. Fehlercode der Regelung -> Fehlermeldung.
- Annahme der Antworten: `bus.angenommen/ignoriert` (Abstand nach 0F 7F, Schwelle 30 ms) am Oszi bestätigen.
- **Antwortzeit misst die Firmware selbst** (dauerhaft): Startbit an IO16 + 11 Bit = Ende Stoppbit, erste Flanke an IO48 =
  eigenes Startbit; `/status.json` -> `bus.antwortzeit_us` (min/mittel/max, über 600 µs -> Hinweis). Prüfimpuls:
  `bus.pruefimpuls_auffaellig` zählt Rahmenfehler/unbekannte CPU-Telegramme bis 200 ms danach. Oszi nur noch zur Bestätigung.
- Relais-Halten (Klopftest, `halten` senken bis zum Abfall, ×2).
- **Nach dem Flashen prüfen:** Ende der S4-Diagnose ohne Bypass; Regelung aus bei Board an USB -> Meldung „Regelung sendet nicht mehr“.
- **Schornsteinfeger-Prüfschalter am Dummy prüfen:** im ESP-Betrieb in S4-Diagnose 4 auf „Hand“ und zurück. Erwartet: Relais für Brenner und Pumpen
  fallen hörbar ab, ESP bleibt aktiv, 0 Busfehler, danach normaler Betrieb.
- Codierung schreiben: am Dummy geprüft (18.12.2026, NOTES.md), auch das Nachziehen der Schaltuhr.
- **Display:** Inhalte und Bedienung noch zu klären, Firmware dafür fehlt.
