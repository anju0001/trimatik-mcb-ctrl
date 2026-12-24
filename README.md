# Viessmann Trimatik-MC/B: Bus A/B und ESP32-Erweiterung

> [!TIP]
> **8 bestückte Platinen (PCBA) abzugeben:** [Anzeige auf Kleinanzeigen](https://www.kleinanzeigen.de/s-anzeige/viesmann-trimatik-mc-b-datenlogger-steuerung-erweiterung/3601704564-176-21053).
> Details und was man noch selbst löten muss: [Platinen abzugeben](#platinen-abzugeben).

> [!NOTE]
> **Stand 24.12.2026, Firmware 1.4.2: Das Board ist voll einsatzbereit** und in einer echten Heizung eingebaut. Dort liest es bisher
> mit; die Übernahme von Schaltern und Zeitprogrammen ist an einer Test-Regelung im Dauerlauf erprobt (19,5 Stunden ohne Neustart und
> ohne Busfehler), an der laufenden Heizung steht sie noch aus. Bedient wird über die Web-UI, ein Display ist nicht mehr geplant.
>
> Es bleibt ein Selbstbauprojekt mit 230 V auf der Platine: erst mitlesen lassen und die Anzeige prüfen, dann steuern.

**Kurz gesagt: Das Projekt hebt eine alte Heizungsregelung aus den 90ern in die Gegenwart.** Die Trimatik-MC/B
bleibt, wie sie ist, und regelt weiter zuverlässig. Eine kleine Zusatzplatine bringt Messwerte, Zeitprogramme und
Bedienung ins Heimnetz: ansehen und steuern per Browser statt mit Drehknöpfen und Steckschaltuhr.

Reverse-Engineering der Viessmann **Trimatik-MC/B** (Nr. 7450 361) und eine ESP32-S3-Platine, die in der
Regelung mitliest und bei Bedarf Schaltuhr und Bedienfeld übernimmt (Web-UI im Heimnetz).

Gemessen an einer Ersatzteil-Regelung mit Dummy-Fühlern (Anlagenschema A), Oszi Voltcraft DSO-3062C
(= Hantek DSO5062B) und Arduino-Uno-Mitlesern.

## Was kann dieses Projekt?

Ziel ist ein ESP32-Board, das unsichtbar im X4-Flachkabel der Regelung sitzt. Was davon in der Firmware schon steckt
und was noch kommt, steht in [firmware/x4esp/README.md](firmware/x4esp/README.md).

**1. Logger (Standard, nur mitlesen)**
Nach dem Einbau liest der ESP nur mit und greift nirgends ein (Steuerungslevel 0). Er sieht alles, was zwischen
CPU, Schaltuhr und Bedienfeld läuft:
- Temperaturen: außen, Kessel, Speicher (Warmwasser), Vorlauf Mischerkreis (wenn vorhanden), Anzeige der Schaltuhr; optional Vor- und Rücklauf über 2 × DS18B20
- Relais: Brenner, Heizkreispumpe(n), Speicherladepumpe, Zirkulation, Mischer
- Stellungen der 6 Drehknöpfe und der Pumpenschalter, Zustand der beiden LEDs
- Schaltuhr: welche Kanäle gerade ein sind (Heizkreis A/B, Warmwasser, Zirkulation), Datumswechsel, Codierebene
- Störmeldungen und die Codierung der Regelung (nur lesen)

Anzeige über die Web-UI. Andere Systeme (z. B. Home Assistant) lesen die Werte über eine
[JSON-API](firmware/x4esp/README.md#lese-api) oder bekommen sie ab 1.3.0 [per MQTT](firmware/x4esp/README.md#mqtt-und-home-assistant) (beim Mitlesen erprobt). Wer nur Daten will, kommt auch ohne Platine aus: das Protokoll steht in [BUSPROTOKOLL.md](BUSPROTOKOLL.md),
ein einfacher Mitleser mit Arduino Uno liegt in `uno/bus_sniff/`.

**2. Steuerung (auf Wunsch)**
Der ESP kann Bedienfeld und/oder Schaltuhr übernehmen. Dazu spielt er der CPU die Knöpfe und die Schaltuhr vor,
die Regelung selbst bleibt unverändert und regelt wie gewohnt.

| Steuerungslevel | Drehknöpfe / Pumpenschalter | Kanäle / Zeitprogramme |
|---|---|---|
| 0 nur mitlesen (Standard) | Original-Bedienfeld | Original-Schaltuhr |
| 1 Vollsteuerung | ESP | ESP |
| 2 nur Kanäle (Schaltuhr-Ersatz) | Original-Bedienfeld | ESP |
| 3 nur Schalter | ESP | Original-Schaltuhr |

- **Zeitprogramme im ESP:** bis zu 10 Zeiträume pro Tag und Kanal, Tage frei kombinierbar, auch über Mitternacht;
  Uhrzeit per NTP, auf Wunsch mit batteriegepufferter Uhr (RTC) an J3, dann stimmt sie auch nach einem Stromausfall ohne
  Internet. Alternativ ein Modus, der genau dem Modell der Original-Schaltuhr entspricht.
- **Andere Einstellwerte zu festen Zeiten** (ab 1.4.0, noch nicht an einer Regelung erprobt): zum Beispiel samstags 10 bis 14 Uhr Warmwasser
  60 °C, danach gilt wieder der normale Wert. Auch für die Raumtemperatur normal und reduziert.
- **Warmwasser jetzt aufheizen** (ab 1.4.1, noch nicht an einer Regelung erprobt): Ein Knopf heizt den Speicher sofort auf die eingestellte
  Temperatur, unabhängig von Programmwahl und Zeitprogramm. Die Heizung pausiert so lange, danach gilt wieder alles wie vorher.
- **Programme der Schaltuhr lernen:** Der ESP merkt sich je Wochentag, wann die Uhr schaltet, und übernimmt fertig gelernte Tage in seine
  eigenen Programme. Nach etwa einer Woche kennt er sie alle; wer sie von Hand ändert, behält seine Fassung.
- **Sanfter Wechsel:** Beim Umschalten auf den ESP gelten die Einstellungen weiter, die gerade am Bedienfeld stehen.
- **Vorrang mit Hinweis:** Steuert der ESP einen Teil, gelten seine Werte; wer trotzdem am Original dreht, bekommt einen
  Hinweis (in der Web-UI).
- **Codierung ändern** nur in einem geschützten Expertenmodus mit Freigabecode, Gefahrenhinweis und Bestätigung.
- **Bedienung:** Web-UI im Heimnetz (Status als gezeichnetes Bedienfeld, Wochenplan-Editor, Meldungen, Einstellungen).
- **WLAN einrichten ohne Neubau der Firmware:** Findet das Board kein bekanntes Netz, öffnet es das WLAN „Trimatik-Einrichtung“.
- **Updates über die Webseite** mit signierter Datei aus den [Releases](https://github.com/anju0001/trimatik-mcb-ctrl/releases). Startet die neue Version nicht richtig oder ist sie nicht erreichbar, kehrt das Board von
  selbst zur vorigen zurück.
- **Verlauf:** Diagramme über 24 Stunden und 7 Tage, Archiv über mehrere Monate im Flash, Export als CSV.
- **Erweiterbar:** An J3 lassen sich I2C-Teile wie eine RTC oder ein Display anschließen, siehe [Erweiterungsanschluss J3](#erweiterungsanschluss-j3).

**3. Sicherheit: im Zweifel original**
- Fünf Relais trennen nur die nötigen Leitungen auf. **Stromlos ist alles wie original durchverbunden** (Bypass), ebenso
  bei gezogenem Jumper JP1.
- Ein Hardware-Watchdog lässt die Relais abfallen, wenn die Firmware hängt. Die Firmware prüft sich selbst (Rücklesen
  der Ausgänge, Prüfimpuls auf dem Bus) und geht bei Fehlern in den Bypass.
- Das Originalkabel bleibt unangetastet, der Rückbau ist jederzeit möglich.

## Stand (Dezember 2026)

- **Bus A/B** (CPU ↔ Schaltuhr, 1200 Bd 8E1) vollständig entschlüsselt: [BUSPROTOKOLL.md](BUSPROTOKOLL.md)
- **Bedienfeld**: 6 Drehschalter (4-Bit-Kodierung) + 2 LEDs, Matrix-Abfrage über X4 dekodiert
- **Stecker 58** (Fernbedienung-F): PWM-Telegramme gemessen, ohne Fernbedienung nur Abfragen, nicht weiter verfolgt
- **X4-Board v2.3** als Prototyp aufgebaut und getestet: Netzteil, Relais, Watchdog, Bus-Brücke A/B, alle 26 Koppelpunkte
- **Firmware `x4esp`** 1.2.1:
  - Mitlesen, Übernahme der Drehschalter und der Kanäle (Level 1 und 3), Antwort an die CPU ≈ 0,1 ms nach der Stoppbitmitte
    (Fenster ≈ 1 ms)
  - Web-UI: Bedienfeld und Schaltuhr bedienbar wie am Gerät (auch am Handy), Programmeditor, Verlauf, Meldungen, Einstellungen als
    Datei sichern
  - Codierung anzeigen, sichern und im Expertenmodus ändern: geschrieben, nach Aus/Ein bestätigt und zurückgestellt
  - DS18B20 für Vor- und Rücklauf, batteriegepufferte Uhr DS3231 an J3
  - WLAN-Einrichtung, signierte Updates mit Rückfall, Verlauf-Archiv mit CSV-Export, Lese-API
  - Offen: Uhrzeit von Hand ([Konzept](firmware/x4esp/UPDATE_KONZEPT.md))
- **In einer echten Heizung eingebaut** (seit 19.12.2026), dort bisher nur mitlesend. Steuern ist an der Test-Trimatik erprobt.
  Der Nachbau setzt Erfahrung mit Löten, Messen und Arbeiten an 230 V voraus.

## Viessmann-Teile

| Teil | Nummer |
|---|---|
| Regelung Trimatik-MC/B | 7450 361 |
| CPU-Platine (Intel 80C52) | 7458365 |
| Schaltuhr-Platine (X1–X4, passiv) | 7458366 (Aufdruck VI7407130) |
| Fernbedienung-F (Stecker 58, nicht vorhanden) | 7450025 |
| Betriebsanleitung / Diagnose- und Codieranleitung | 5581081 / 4536698 |

## Platinen abzugeben

Von der Platine v2.3 gebe ich **8 Platinen in der PCBA-Variante** ab: Optokoppler, Schieberegister, Relais, Watchdog,
Widerstände, Dioden usw. sind ab Werk bestückt:
[Anzeige auf Kleinanzeigen](https://www.kleinanzeigen.de/s-anzeige/viesmann-trimatik-mc-b-datenlogger-steuerung-erweiterung/3601704564-176-21053).

- Selbst zu besorgen und einzulöten sind nur noch **Netzteil PS1 (IRM-03-5), Netzklemme X1, Wannenstecker J1–J3,
  Fühlerklemmen J4/J5, Buchsenleisten fürs DevKit und JP1**, dazu Stecker, Kabel und Pfostenbuchsen. Alles steht
  in der Teileliste [hardware/bestellliste/](hardware/bestellliste/) (`bestellliste_reichelt_pcba.csv` zum Import
  in den Warenkorb).
- Außerdem nötig: ESP32-S3-DevKit N16R8 (z. B. [dieses](https://www.amazon.de/Heemol-ESP32-S3-DevKitC-1-N16R8-Entwicklungsboard-ESP32-S3-WROOM-1-Mikrocontroller/dp/B0FZGSR8NS);
  Lötbrücke „RGB“ öffnen, siehe Schritt 4), optional DS18B20.
- Danach wie unten beschrieben bestücken, prüfen und flashen (ab Schritt 5).
- Für Leute, die selbst löten und messen können; die Firmware wird weiterentwickelt (Stand siehe oben).

## Wie baue ich das nach?

Kurzfassung, Details stehen in den verlinkten Dateien. **Vorher die Sicherheitshinweise unten lesen.**

1. **Passt meine Regelung?** Trimatik-MC/B mit Schaltuhr-Platine 7458366 und CPU-Platine 7458365: Zwischen beiden
   läuft ein 26-poliges Flachkabel (X4). Die X4-Belegung steht in `messungen/X4_messtabelle.md`, das Protokoll in
   [BUSPROTOKOLL.md](BUSPROTOKOLL.md). Andere Trimatik-Ausführungen können abweichen.
2. **Variante wählen:**
   - **Handlöt-Variante** (`hardware/x4_pcb/fab/`): bedrahtete Teile, Widerstände und Dioden 1206, alles selbst löten.
   - **Bestückungsvariante PCBA** (`hardware/x4_pcb/fab_pcba/`): SMD wird von einem Bestückungsservice bestückt,
     nur Stecker, Buchsenleisten und Netzteil lötet man selbst.
3. **Platine fertigen lassen:** bei einem Leiterplattenfertiger nach Wahl das Gerber-ZIP (`x4board_gerber.zip`)
   hochladen: 2 Lagen, 1,6 mm, 143 × 100 mm. Für die PCBA-Variante zusätzlich Stückliste und Positionsdatei aus
   `fab_pcba/bestueckung/` hochladen und in der Vorschau Lage und Polarität der gepolten Teile prüfen
   (siehe [hardware/x4_pcb/README.md](hardware/x4_pcb/README.md)).
4. **Teile kaufen:** [hardware/bestellliste/](hardware/bestellliste/) enthält eine Teileliste mit Reichelt-Artikelnummern
   als Kaufhilfe, auch als CSV zum Import in den Warenkorb (`bestellliste_reichelt.csv` bzw. `_pcba.csv` für die
   THT-Teile der PCBA-Variante). Dazu:
   - ESP32-S3-DevKit **N16R8** (Pinbelegung DevKitC-1, z. B. [dieses](https://www.amazon.de/Heemol-ESP32-S3-DevKitC-1-N16R8-Entwicklungsboard-ESP32-S3-WROOM-1-Mikrocontroller/dp/B0FZGSR8NS); Reihenabstand des Klons nachmessen,
     siehe Hardware-README). **Die RGB-LED an GPIO48 abtrennen** (Lötbrücke „RGB“ auftrennen, GPIO48
     liest die Busleitung zur CPU zurück),
   - zwei neue 26-polige Flachkabel (CPU-Platine → J1, J2 → Schaltuhr-Platine); das Originalkabel bleibt für den Rückbau,
   - optional: DS18B20 für Vor-/Rücklauf.
5. **Bestücken und prüfen:** Reihenfolge und Prüfschritte vor dem ersten Netzanschluss in
   [hardware/x4_pcb/README.md](hardware/x4_pcb/README.md), Abschnitt „Bestücken“ (u. a. Durchgang J1 ↔ J2 an allen
   26 Pins bei stromlosen Relais, kein Kurzschluss 5 V / 3V3, erster Test ohne DevKit).
6. **Firmware flashen:** [firmware/x4esp/](firmware/x4esp/) mit PlatformIO bauen, `include/secrets.h` aus
   `secrets.h.example` anlegen (WLAN, OTA-Passwort). Erstes Flashen über den UART-USB-Anschluss des DevKit, Board
   dabei **nicht** in der Regelung; den nativen USB-Anschluss nie benutzen. Später Updates per OTA oder über die Webseite.
7. **Einbau:** Regelung **spannungsfrei** schalten. Platine in den freien Einschub über der CPU-Platine,
   Isolierfolie darunter. Kabel CPU-Platine → J1 „CPU“, J2 „→ X4 Platine“ → Schaltuhr-Platine, 230 V an X1.
   Ohne Strom oder bei gezogenem Jumper JP1 ist alles wie original durchverbunden.
8. **Inbetriebnahme:** Nach dem Flashen liest der ESP **nur mit** (Steuerungslevel 0). Erst prüfen, ob Messwerte,
   Schalterstellungen und Schaltuhr-Kanäle in der Web-UI stimmen; erst danach eine Übernahme (Level 1–3) einschalten.
   Am besten zuerst an einer Test-Regelung mit Festwiderständen statt Fühlern ausprobieren.

## Display: vorgesehen, aber nicht umgesetzt

Geplant war ein 3,1"-E-Paper-Display mit Touch direkt an der Regelung. **Nach Einbau und Nutzung des Boards hat sich dafür kein
Bedarf mehr ergeben:** Die Web-UI auf Handy oder PC zeigt und kann alles Nötige. Die Firmware unterstützt deshalb kein Display, und ich
plane es auch nicht. Der Anschluss J3 bleibt auf der Platine und lässt sich als Display- oder als
[Erweiterungsanschluss](#erweiterungsanschluss-j3) nutzen.

**Wer ein Display einbaut, kann gern einen Pull Request erstellen.** Vorarbeit dafür, am Gerät nicht erprobt:

- **Teile:** Good Display **GDEY031T10-T21** (240 × 320, schwarz/weiß, Treiber UC8253 über SPI, kapazitiver Touch FT6336U
  über I2C) und der Adapter **ESP32-FTS02-CV031**. Beim Kauf prüfen, ob der Adapter dabei ist. Am Adapter den Schalter
  „Resistance_select“ auf **0,47 Ω** (UC-Treiber) stellen; **keine 5 V** an den Adapter legen (versorgt wird aus 3,3 V über J3).
- **Anschluss:** J3 → 14-poliges Flachkabel → Stiftleiste 2 × 20 in der Pi-Buchse des Adapters, die 14 Adern werden angelötet.
  Die Adapter-Pins stehen in der Tabelle unten.
- **Firmware:** SCK und MOSI gehen auch an die Schieberegister, über die der ESP die Schalter stellt. Jede Übertragung zum Display
  muss deshalb mit `hw::spiLock()` / `hw::spiUnlock()` gesperrt werden und **kurz** sein: Ohne neuen Takt an die Schieberegister fallen
  die Relais nach ≈ 0,47 s ab, ab 0,3 s Stillstand geht die Firmware selbst in den Bypass. Touch und RTC teilen sich den I2C-Bus.

## Erweiterungsanschluss J3

J3 (Wannenstecker 2 × 7, gewinkelt, Ader n = Pin n) führt 3,3 V, I2C, SPI und vier weitere ESP-Leitungen nach außen. Er ist für ein
Display oder für andere Erweiterungen nutzbar, auch an der vorhandenen Platine v2.3.

| J3 | Signal (ESP32-S3) | Als Displayanschluss | Als Erweiterungsanschluss | Adapter P1 |
|---|---|---|---|---|
| 1 | 3V3 | Versorgung | Versorgung, zusammen höchstens ≈ 50 mA; 5 V gibt es hier nicht | 1 |
| 2, 4, 10, 13 | GND | GND | GND | 6, 9, 14, 20 |
| 3 | SCK (IO12, über 47 Ω) | SPI-Takt | nur mit Sperre, geht auch an die Schieberegister | 23 |
| 5 | MOSI (IO11, über 47 Ω) | SPI-Daten | nur mit Sperre, geht auch an die Schieberegister | 19 |
| 6 | IO10 | CS | frei ohne Display | 24 |
| 7 | IO9 | D/C | frei ohne Display | 22 |
| 8 | IO14 | BUSY | frei ohne Display | 18 |
| 9 | EN | RST | Reset des ESP32, **nie auf Low ziehen** | 11 **und** 37 (brücken) |
| 11 | IO43 | Touch-SDA | **I2C-SDA**, gemeinsam nutzbar | 33 |
| 12 | IO0 | Touch-SCL | **I2C-SCL**, gemeinsam nutzbar; muss beim Einschalten HIGH sein | 31 |
| 14 | IO3 | Touch-INT | frei ohne Display; Strapping-Pin, beim Einschalten nicht fest beschalten | 35 |

**Alle Signale vertragen nur 3,3 V.** Sie gehen ohne Schutzbeschaltung an den ESP32. Außer der RTC braucht jede Erweiterung eigene
Unterstützung in der Firmware. Über zusätzliche Pfostenbuchsen auf dem Flachkabel hängen mehrere Teile gemeinsam an J3.

- **Batteriegepufferte Uhr (RTC, DS3231):** erprobt, die Firmware erkennt sie selbst und hat die Uhrzeit nach dem Einschalten
  sofort, noch bevor das WLAN steht.
- **Erweiterungsplatine (Konzept):** Über dem X4-Board ist ein weiterer Einschub mit gleicher Breite und 60 mm Tiefe frei. Dort
  passt eine Platine von 143 × 60 mm hinein, verbunden über einen Stecker identisch zu J3.

Weitere Regeln (Adressen, Pull-ups, Strom) und Maße: [hardware/x4_pcb/ERWEITERUNG_J3.md](hardware/x4_pcb/ERWEITERUNG_J3.md).

## Ordner

| Ordner | Inhalt |
|---|---|
| [BUSPROTOKOLL.md](BUSPROTOKOLL.md) | Protokoll Bus A/B (Abfragen, Messwerte, Relais, Codierung) |
| [NOTES.md](NOTES.md) | Laborbuch: alle Messungen und Entscheidungen in zeitlicher Reihenfolge |
| [hardware/x4_pcb/](hardware/x4_pcb/) | X4-Board (KiCad, Generator-Skripte, Fertigungsdaten), Erweiterungsanschluss J3 |
| [hardware/schaltplan/](hardware/schaltplan/) | Schaltplan-Beschreibung `esp32_x3_schaltplan.md` (Pflichtregeln für die Firmware), HTML-Fassungen |
| [hardware/bestellliste/](hardware/bestellliste/) | Bestellliste Reichelt (Markdown + CSV im Reichelt-Importformat) |
| [firmware/x4esp/](firmware/x4esp/) | Firmware ESP32-S3 (PlatformIO, Arduino-Core) |
| [uno/](uno/) | Arduino-Uno-Helfer: `bus_sniff` (Mitleser A/B), `bus_emu` (Schaltuhr-Emulator), `panel_scan` (Schalterkodierung), `ds18b20_check` |
| [oszi/](oszi/) | Python-Client für das Hantek-Oszi (`hantek.py`) und Mess-/Auswerteskripte |
| [messungen/](messungen/) | Rohdaten und Screenshots: `stecker58/`, `ab/` (Bus A/B), `x4scope/` (X4-Flachkabel), Messtabellen X3/X4 |
| [doku/](doku/) | `archiv/` (ältere Schaltplanstände) |

Anleitungen, Datenblätter und Forumsmaterial von Dritten sind hier nicht enthalten.

## Oszi-Skripte

`oszi/hantek.py` spricht das Hantek-USB-Protokoll (kein SCPI). Einstellungen per Settings-Write wirken teils nur
in der Anzeige; Zeitbasis und Triggermodus deshalb über Tastendrücke setzen. Vor jeder Aufnahme Trigger auf
Normal stellen und das Menü schließen (Details in `NOTES.md`, Abschnitt „Oszi“). Skripte schreiben in das
aktuelle Verzeichnis bzw. nach `messungen/x4scope/`.

## Danke

- [TrimatikLogger](https://github.com/cenders77/TrimatikLogger) von Christian-77: Grundlage für das Protokoll A/B
- Viessmann Community, Thread 321028 (Trimatik-MC, Stecker 58)

## Lizenz

Copyright © 2026 Andreas Jutzy (GitHub [anju0001](https://github.com/anju0001), [blog.schmuffeln.de](https://blog.schmuffeln.de)).

Alles in diesem Repository (Firmware, Skripte, Platine/KiCad-Daten, Schaltpläne, Dokumentation, Messdaten) steht unter
**[CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/deed.de)**, Volltext in [LICENSE](LICENSE):
nachbauen, ändern und weitergeben für private und andere **nicht kommerzielle** Zwecke mit Namensnennung und unter
gleichen Bedingungen.

**Kommerzielle Nutzung** (z. B. Verkauf von Platinen, Bausätzen oder fertigen Geräten, Einbau gegen Bezahlung,
Verwendung in Produkten) ist nur mit vorheriger Genehmigung erlaubt. Anfrage bitte über GitHub (anju0001) oder
den Blog.

## Achtung

Arbeiten in der Regelung nur spannungsfrei. Auf X4-18 liegen ≈ 23 V, auf dem Board 230 V.
Alles ohne Gewähr, Nachbau auf eigenes Risiko.
