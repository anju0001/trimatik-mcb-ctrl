# Konzept: Updates, Internet-Schalter, Uhrzeit, WLAN-Einrichtung (Stand 19.12.2026)

**Umgesetzt** (seit 1.1.0): WLAN-Einrichtung, Update mit signierter Datei über die Webseite, Rückfall-Check, Probezeit mit Rückfall.
**Offen:** Internet-Schalter, Uhrzeit von Hand.
**Verworfen** (19.12.2026): Update-Suche und Download durch das Board. Eine TLS-Verbindung braucht grob 40 bis 50 kB, am Stück frei sind ≈ 53 kB;
das ist neben dem Bus (Antwortfenster ≈ 1 ms) zu knapp. Stattdessen von Hand: Datei aus den GitHub-Releases laden, über die Webseite einspielen.

## Einstellung „Internet“ (ab Werk aus)
- **Aus ist aus:** keine Verbindung ins Internet, auch kein NTP und keine Namensauflösung. Kein lokaler Zeitserver als Ersatz.
- **An:** Uhrzeit per NTP.
- Text an der Einstellung: „Ohne Internet gibt es keine automatische Uhrzeit. Die Uhrzeit dann
  von Hand stellen, auch nach jedem Stromausfall.“
- Die Web-UI selbst lädt nie etwas aus fremden Quellen.

## Uhrzeit von Hand
- Datum und Uhrzeit eingeben oder mit einem Tipp vom Handy/PC übernehmen. Sommerzeit rechnet der ESP selbst.
- Die Zeit muss einen Neustart (Update) überstehen; am Board prüfen. Das Board hat **keine Batterie**: ohne RTC (unten) nach einem Stromausfall
  ist sie weg -> Meldung „Uhrzeit stellen“, bis dahin gelten die Kanäle der Schaltuhr (Rückfall ist schon vorhanden).
- **RTC mit Batterie (v2.3: Modul an zusätzlicher Buchse auf dem J3-Kabel; nächste Platine: fest bestückt):** Findet der ESP beim Start eine RTC (I2C 0x68), nimmt er deren Zeit, wenn sie gültig ist
  (DS3231: Oszillator-Stopp-Flag), und stellt sie bei jeder NTP- oder Handeinstellung nach. Gespeichert wird UTC. Ohne RTC
  Verhalten wie oben. Teilt sich den I2C mit dem Touch (0x38). Beim Start erkennen, ohne Einstellung; Fehlen oder Ausfall im Betrieb darf
  nichts blockieren (I2C mit Zeitlimit, nicht in der Hauptschleife). In der Web-UI anzeigen: RTC gefunden, Zeit gültig, Batterie leer.
- Idee, am Board zu prüfen: Das Mitternachtsbit der Schaltuhr (`0F 7F` -> `A0`, ≈ 1 min vor 0:00) zur täglichen Kontrolle
  der Abweichung. Nur so genau wie die Schaltuhr, liefert keinen Wochentag -> höchstens Hinweis, nicht automatisch stellen.

## Offizieller Weg und eigene Firmware (Entscheidung 19.12.2026)
- **Offizieller Weg** (Release-Firmware, Upload über die Webseite): nur signierte Dateien, ohne Ausnahme und ohne Schalter.
- **Selbst gebaut:** per USB oder mit eigenem OTA-Passwort flashen, ohne Signatur und auf eigene Verantwortung. Von der Release-Firmware aus geht
  das beim ersten Mal nur per USB, sie enthält kein OTA. Wer den Upload über die Webseite nutzen will, trägt eigene Schlüssel ein (README).

## Update: nur auf Knopfdruck, nie automatisch
1. Datei von Hand aus den GitHub-Releases laden; die Firmware-Seite verlinkt dorthin.
2. Über die Web-UI hochladen: in den PSRAM, Größe und **Signatur** prüfen (ECDSA P-256, öffentlicher Schlüssel in der Firmware,
   privater Schlüssel nie im Repo). Die Steuerung läuft weiter.
3. **Rückfall-Check** (unten), dann ausdrückliche Bestätigung.
4. Bypass, Schreiben in die andere OTA-Partition, Neustart.
5. Selbsttest vor der Freigabe: Bus ohne Fehler, Panel gelesen, WLAN und Web-UI da. Sonst zurück zur alten Version
   (Rollback ist im Bootloader aktiv; `verifyRollbackLater()` überschreiben, sonst gibt der Arduino-Core sofort frei).
   Kein WLAN allein darf kein Rollback auslösen, wenn der Router gerade aus ist.

## Rückfall-Check: Was ändert sich, wenn die Original-Regelung übernimmt?
Gebraucht vor einem Update, vor dem Umschalten auf ein Level mit weniger ESP-Steuerung und jederzeit in der Übersicht, denn
auch bei ESP-Ausfall oder gezogener JP1 gelten sofort Panel und Schaltuhr.
- Schalter und Pumpenschalter: Vergleich ESP-Sollwert <-> Panel, je Abweichung eine Anweisung („Neigung am Panel auf 1,4
  stellen, steht auf 1,2“). Die Liste aktualisiert sich beim Drehen und hakt ab.
- **Lernfortschritt der Schaltuhr auf derselben Seite:** „n von 7 Tagen gelernt“, Stand je Wochentag (gelernt, offen, unklar,
  geändert). Für gelernte Tage Vergleich ESP-Programm <-> Uhrprogramm je Kanal mit den abweichenden Zeiten, für die übrigen
  ausdrücklich „noch nicht vergleichbar“, nie stillschweigend als gleich werten.
- Während dieser Anpassung keine Meldungen „am Panel verstellt – ignoriert“.
- Kanäle: Vergleich ESP <-> Kanalbyte der Schaltuhr **jetzt**. Deren Programme sind nicht lesbar, nur lernbar: gelernte Programme
  zum Vergleich anbieten, sonst Hinweis, die Schaltuhr von Hand zu prüfen. Programme im erweiterten Modus
  (> 4 Zeiträume, über Mitternacht) kann die Uhr nicht abbilden -> ausdrücklich sagen.
- Handvorgaben von Kanälen gehen beim Neustart verloren -> erwähnen.
- Keine Pflicht: „Trotzdem fortfahren“ bleibt möglich. Dauer nennen (bisher gemessen: ≈ 20 s Übertragen per OTA und ≈ 16 s
  bis zur Übernahme); dazu, dass es bei einem Fehlschlag **dauerhaft** bei der Original-Regelung bleiben kann.
- Nach dem Update: Meldung „ESP steuert wieder, Version x.y“ oder „Update fehlgeschlagen, alte Version läuft“.

## WLAN-Einrichtung
- WLAN-Daten im NVS statt in der Firmware. **Release-Dateien dürfen keine Zugangsdaten enthalten**: Release-Build ohne
  `secrets.h`, dazu automatische Prüfung der fertigen Datei vor dem Veröffentlichen.
- Vorhandene Geräte: Daten aus `secrets.h` beim ersten Start einmalig in den NVS übernehmen.
- Ohne gespeicherte Daten öffnet der ESP ein Einrichtungs-WLAN mit einer Seite **nur** für die WLAN-Daten, keine Bedienung der Heizung.
- Geänderter Router: Einrichtungs-WLAN nach längerer Zeit ohne Verbindung zusätzlich öffnen, Verbindungsversuche laufen weiter.
- ArduinoOTA (Passwort in `secrets.h`) nur noch in Entwicklungs-Builds.

## Reihenfolge
1. Versionsnummer, WLAN-Daten im NVS, Einrichtungs-WLAN. 2. Internet-Schalter, Uhrzeit von Hand. 3. Rückfall-Check.
4. Datei-Upload mit Signatur und Rollback. Jeder Schritt einzeln am Dummy geprüft.

## Ergänzungen aus der Durchsicht (18.12.2026)
- **Selbsttest nach dem Update:** Nur Mitlesen genügt nicht. Freigabe erst nach einer echten Übernahme: Relais an, Prüfimpuls ok, mindestens 90 s
  Antworten ohne Störungsblinken. WLAN nur beim ersten Start nach dem Update binnen einiger Minuten verlangen, später nie.
- Stromausfall im Prüffenster führt zum Rollback: als Meldung anzeigen. Gespeicherte Daten erst nach der Freigabe endgültig umstellen, die
  alte Version muss sie nach einem Rollback lesen können.
- **Datei-Upload an das Expertenpasswort binden**, ältere Version nur mit Bestätigung. Geschriebenes vor dem Umschalten zurücklesen (Hash).
- Einrichtungs-WLAN ist offen (Entscheidung 19.12.2026): Mit Passwort käme im Notfall niemand hinein. Dafür geht dort nur das WLAN.
- Zweiten öffentlichen Schlüssel vorsehen (Verlust des privaten Schlüssels).
- Zuerst umbauen: Ohne `secrets.h` fehlt heute der ganze Webserver.
- Reihenfolge: Rückfall-Check vor dem Internet-Schalter. Export der Einstellungen als Datei vorsehen.
