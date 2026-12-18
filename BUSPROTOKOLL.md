# Trimatik-MC/B – Bus A/B zwischen CPU (80C52) und Schaltuhr: Protokoll (Stand 5.12.2026)

Gemessen an der Ersatzteil-Regelung (Schema A, Kesselcodierstecker Cb, Dummy-Fühler) mit Oszi und Uno-Mitleser
(`uno/bus_sniff/`). Rohdaten: `uno/bus_sniff/codier_log.txt`, `messungen/x4scope/*log.txt`; Herleitung in `NOTES.md`.

## Physik
- 5-V-Logik, open collector, Pull-ups beider Leitungen auf dem CPU-Board. Ruhe 5,1 V, Low ≈ 0 V.
- **B = X4-9: CPU sendet.** **A = X4-10: Schaltuhr antwortet.** GND = X4-5.
- 1200 Bd, 8E1, LSB zuerst.
- Die Schaltuhr antwortet **0,2–0,3 ms** nach dem Stoppbit der Abfrage.

## Zyklus (≈ 1,7 s, läuft ständig)
```
B: <Break/00>  0F 7F        A: 80            Status der Uhr
B:             0F 45        A: kk            Kanalbyte
B:             [0F 6x       A: cc]           nur nach Codierebene: Codierung zurücklesen
B:             [1F 6x cc]                    nur nach Einschalten: Codierung an die Uhr
B:             1F 2F ee | 3F 2F ee           Fehlercode für die Uhranzeige
B:             1F 3A dd                      Wert für die Uhranzeige (/2)
B:             1F nn vv                      ein Messwert reihum: 25, 26, 31 … 37
```
- `0F xx` = Abfrage an die Uhr (1 Byte Antwort auf A).
- `1F xx vv` = Meldung der CPU (keine Antwort).
- `3F xx vv` = Meldung mit Störung.
- `5F 7F 80` = Quittung der CPU auf „Codierebene aktiv“.

Weitere Abfragen gibt es nicht, auch nicht in den S4-Diagnosestellungen 1–10.

## Abfragen der CPU an die Uhr
| Abfrage | Antwort | Bedeutung |
|---|---|---|
| `0F 7F` | `80` | Uhr da, Normalbetrieb |
| `0F 7F` | `84` | Uhr in der Codierebene (Bit 0x04). CPU antwortet mit `5F 7F 80`. |
| `0F 7F` | `A0` | Datumswechsel (Bit 0x20): etwa die letzte Minute vor 0:00 Uhrzeit der Uhr, gemessen 7.12.2026 (34 Zyklen, ≈ 60 s); in der Codierebene folgerichtig `A4` |
| `0F 45` | Kanalbyte | je Kanal 2 Bits, 1 = ein: **HK A 0x11 · HK B/Mischer 0x22 · Warmwasser 0x44 · Zirkulation 0x88** |
| `0F 67`, `66`, `65`, `64` | Codierbyte | nach Verlassen der Codierebene, jedes Byte 2× abgefragt, Runde ≈ 20 s |

**Ohne Antwort:** Die Panel-LEDs blinken rot/grün im Wechsel (Störung „Schaltuhr nicht angeschlossen“), aber erst nach
**25–55 s** ohne gültige Antwort (Emulator-Test 6.12.2026: 25 s ≈ 15 Zyklen ohne Antwort -> keine Störung; dauerhaft
aus -> Blinken nach ≤ 55 s). Kommen wieder Antworten, verschwindet die Störung von selbst. Auf dem Bus ist die Störung
nicht zu sehen (`1F 2F` bleibt `00`), nur an den LED-Leitungen X4-19/20.

**Antwortfenster (Emulator-Test 6.12.2026, `uno/bus_emu/`):** Die Antwort muss spätestens ≈ 1 ms nach der Mitte des
Stoppbits der Abfrage beginnen (≈ 0,6–0,7 ms nach Ende des Stoppbits). 1,0 ms angenommen, ab 1,4 ms ignoriert.
Erkennbar am Bus: angenommene Antwort -> nächste Abfrage ≈ 34 ms nach `0F 7F`; ignoriert -> nach festem Timeout ≈ 25 ms.
=> ESP muss im RX-Interrupt aus vorbereitetem Wert antworten; Weiterreichen der echten Uhrantwort ist zu langsam.

**Kanäle:** Die Uhr führt ihr Programm selbst aus (ab Werk alle Kanäle 6–22 Uhr, 4 Zeiträume je Tag und Kanal) und meldet nur das Ergebnis.
- Programmieren erzeugt keinen Busverkehr.
- Programmieren beendet den Handbetrieb.
- **Warmwasser aus:** Eine laufende Speicherladung wird nicht abgebrochen, es startet nur keine neue (Codierung 12:00).
- **Heizkreis aus:** Absenkbetrieb, die grüne LED leuchtet.

## Codierung (4 Byte, Original in der CPU, dauerhaft gespeichert)
- **Beim Einschalten** schreibt die CPU die Bytes an die Uhr: `1F 67`, `1F 66`, `1F 65`, `1F 64`.
- **In der Codierebene** ändert die Uhr ihre Kopie.
- **Nach dem Verlassen** liest die CPU die Bytes per `0F 67` … `0F 64` zurück und speichert sie.

| Byte | Inhalt |
|---|---|
| 64 | oberes Halbbyte = Codierung 06 (Kessel max.), unteres = 05 (Vorlauf max.) |
| 65 | oberes Halbbyte = 08 (Neigung Kessel), unteres = 07 (Differenztemperatur) |
| 66 | Bit n = Codierung 1n (0x01 = 10 … 0x80 = 17) |
| 67 | Bit n = Codierung 2n (0x01 = 20 … 0x80 = 27) |

Bedeutung der einzelnen Codierungen: Diagnoseanleitung S. 4-03 (in NOTES.md zusammengefasst).
- Werkseinstellung: `A8 11 68 80`.
- Das Testgerät stand vorher auf 24:01, also `67` = `90`.
- Die Codierungen 00, 01 und 40–47 werden nicht übertragen.

## Meldungen der CPU (Werte, soweit Temperatur: Wert/2 = °C)
| Element | Bedeutung |
|---|---|
| `1F 25` | Relais: 0x80 HKP 20B, 0x40 HKP 20A, 0x20 Mischer auf, 0x10 Mischer zu, 0x08 Zirkulationspumpe, 0x04 Speicherladepumpe, 0x01 Brenner |
| `1F 26` | Kesselcodierstecker (`CB` = Cb, Vitola-biferral) |
| `1F 2F` | Fehlercode: `00` = keiner. Als `3F 2F xy`: x = Sensor-Kennziffer, y = 8 Unterbrechung / 0 Kurzschluss |
| `1F 31` | Außen: **vorzeichenbehaftet**, Wert/4 = °C, Anzeige-geglättet (`81` = −31,75 °C, Uhr zeigt −32; geprüft 18.12.2026) |
| `1F 32` | Vorlauf (nur Mischerkreis) |
| `1F 33` | Kessel |
| `1F 35` | Speicher (`FF`, wenn S3 = 0) |
| `1F 37` | Raum (RS-Fernbedienung) |
| `1F 34`, `1F 36` | ohne Anzeige |
| `1F 3A` | Wert für die Uhranzeige |
| `1F 3n` in S4-Teststellung 1 | Sollwerte: 2 Vorlauf, 3 Kessel, 5 Speicher |
| `1F 3n` in S4-Teststellung 2 | 1 Niveau, 2 Neigung A ×10, 3 Neigung B ×10, 4 Differenztemperatur, 5 Raum normal, 6 Raum reduziert |

`FF` = nicht vorhanden; die Uhr zeigt dann nichts an. Die Uhr liest diese Werte nur mit, sie fordert sie nicht an.

## Folgen für den ESP (Firmware)
1. **Zur CPU spielt der ESP die Uhr.**
   - `0F 7F` beantwortet er mit `80`.
   - `0F 45` beantwortet er mit seinem Kanalbyte.
   - Die Antwort kommt sofort aus dem Empfangs-Interrupt (wie die Uhr 0,2–0,3 ms; spätestens ≈ 0,6 ms nach Ende des Stoppbits, siehe Antwortfenster).
2. **Zur Uhr spielt der ESP die CPU.**
   - Er reicht jedes Telegramm von B Byte für Byte weiter, einschließlich Break und `1F`/`3F`/`5F`.
   - Die Antworten der Uhr speichert er zwischen: `80`/`84`, das Kanalbyte und die Codierbytes.
3. **Vorrang:** Ändert sich das Kanalbyte der Uhr (Handbedienung oder Programm), übernimmt der ESP diesen Wert.
4. **Codierung lesen:** aus `1F 64` … `1F 67` beim Start.
5. **Codierung im Normalbetrieb nur lesen** (Review 6.12.2026; Schreiben nur im geschützten Expertenmodus, s. u.):
   kein eigenes `84`, `0F 6x` mit den Werten der echten Uhr bzw. aus `1F 6x` beantworten, `0F 7F` von der echten Uhr
   durchreichen (Mitternachtsbit 0x20: `A0`, in der Codierebene `A4`). Der ESP liest die Codierung mit und sichert sie;
   ändern an der Schaltuhr oder über den Expertenmodus.
   **Expertenmodus**: Schreiben nur nach Code-Freigabe (GUI oder Display) mit Gefahrenhinweis,
   Auto-Timeout; nur Werte innerhalb der Codiertabelle wählbar (keine freie Hex-Eingabe); Vorher/Nachher + Bestätigung;
   genau ein Schreibvorgang (84 -> 5F 7F 80 -> 0F 64..67 mit neuen Werten); danach Abgleich mit dem nächsten 1F 6x,
   bei Abweichung Warnung; Originalwerte gesichert und auf demselben Weg zurückschreibbar; Protokoll jedes Schreibens.
6. **Bypass-Relais** erst anziehen, wenn die Firmware antwortbereit ist. Hardware-Watchdog (Board v2.1, U6 74HC123):
   Relais und 595-Ausgänge sind nur aktiv, solange RCLK (GPIO45) mindestens alle ≈ 0,45 s eine steigende Flanke
   bekommt -> die 595 aus der überwachten Hauptschleife alle ≤ 100 ms neu latchen (nicht aus einem Timer-ISR, der bei
   hängender Schleife weiterliefe). Zum sofortigen Abfallen GPIO38 (Relais-PWM) auf LOW.
   Sonst blinkt die Regelung nach ≈ 25–55 s „Störung“.
7. **Anzeige:** Messwerte aus `1F 3n` (Wert/2), Relais aus `1F 25`, Störungen aus `3F 2F`.
8. **Unbekannte Abfragen:** Jede `0F xx` ohne festen Wert aus dem Puffer beantworten, den die echte Uhr für genau
   diese Adresse zuletzt geliefert hat (Telegramm trotzdem zur Uhr durchreichen). Damit bleibt der ESP auch bei
   Abfragen stumm-sicher, die nur im Mischerschema vorkommen könnten (bisher nur Schema A mitgeschnitten).

## Anlagenumfang laut Diagnoseanleitung (geprüft 7.12.2026, Kap. 2.5, 3.1, 4.3.6–4.3.10)
- Maximal **zwei Heizkreise**: A ohne Mischer (Pumpe 20A, Kanal 0x11) und B mit Mischer (Pumpe 20B, Mischer 52, Kanal 0x22).
  Mischerkreis wird automatisch erkannt, sobald Mischermotor und Vorlaufsensor (Stecker 2) angeschlossen sind; 17:01 nur
  für die Fehlermeldung. Den Mischer regelt die CPU selbst (Relais auf/zu in `1F 25` 0x20/0x10), der ESP schaltet nur
  den Kanal HK B und liest `1F 32` (Vorlauf).
- **Mit Mischer ändern die Knöpfe ihre Bedeutung:** S5/S6 (Neigung/Niveau) gelten dann für den Mischerkreis, die
  Neigung des Kesselkreises A kommt aus Codierung 08; S1/S2 gelten für Kreis A, wenn eine Fernbedienung-F am Mischerkreis
  hängt. Firmware-Anzeige danach richten (Schema aus `1F 32` ≠ FF).
- **Bedienelemente der MC/B sind fest:** 6 Drehschalter + 2 Pumpenschalter = 26 Matrixkontakte, alle auf dem Board.
  Frei in der Matrix: Zeile X4-16 Spalten A0–A3, B0, B3 (6 Plätze, Belegung unbekannt, auf dem Board nicht bestückt).
- **Zubehör außerhalb von X4:** Fernbedienung-F/-WS/-RS und Schaltmodul-FT hängen an Stecker 58 (nicht über unser
  Board); Werte der RS erscheinen als `1F 37`. Abgasklappe/KNL vermutlich über Kesselseite (`1F 25` Bit 0x02 unbekannt).

## Mischerschema am Dummy (7.12.2026, `uno/bus_sniff/mischer_log.txt`)
Widerstand an Stecker 2 (Vorlauf) + Aus/Ein -> Regelung erkennt HK B, `1F 32` liefert Werte.
- **Keine neuen Abfragen:** weiterhin nur `0F 7F`, `0F 45` (und `0F 64..67` nach Codierebene). Kein neues Element.
- **Pumpenbits bestätigt:** Pumpenschalter A -> 0x40, B -> 0x80 (Gegenprobe A zurück: 0x40 kommt nach ≈ 3 s).
  Abschalten wirkt verzögert (Bit fällt ≈ 0,5–1,5 min später, Pumpennachlauf). Pumpenschalter wirken nur auf die
  CPU-Anforderung (`1F 25` zeigt den Relaiszustand). Im Schema A setzt die CPU 0x80 trotzdem (20B dort ohne Funktion)
  -> Anzeige „Pumpe B“ nur bei erkanntem Mischerkreis.
- Ablauf: 16/27 auf 00 (Pumpen ohne Außentemperaturlogik; Readback 66 68->28, 67 80->00 ✓), S3 = 0 (sonst
  WW-Vorrang 15:01 schaltet die Heizkreispumpen ab, `1D`), S4 Dauernd Normal -> `D0` (20B + 20A + Mischer zu).
- **Kanal HK B aus** (`0F 45` -> `DD`): Relais unverändert, grüne LED bleibt aus (grün zeigt nur Kreis A). In
  Teststellung 1 Vorlauf-Soll 20 °C bei aus und ein (Kennlinie bei 25 °C außen am Anschlag), Kessel-Soll 26,5 -> 28 °C.
- Danach Codierung 16/27 = 01 zurück (Readback 66 = 68, 67 = 80 ✓), S3/S4 zurück, Widerstand an 2 ab.
- **Zweiter Durchgang mit kalten Dummies** (13:04–13:10; außen `C5` ≈ −15 °C, Vorlauf 58 °C, Kessel 72 °C, S3 = 0,
  S4 Normal-Absenk, Codierung ab Werk): Teststellung 1 Vorlauf-Soll 65,5 °C, Kessel-Soll 70–73,5 °C – in der
  Teststellung unabhängig vom Kanal (immer Normal-Soll). Im Betrieb:
  Kanal HK B ein (`FF`): `1F 25` wechselt `E1`/`C1` = Mischer fährt taktend **auf**, Brenner an.
  Kanal HK B aus (`DD`): nach ≈ 30 s `D0`/`C0` = Mischer taktend **zu**, Brenner aus, Pumpen laufen weiter.
  => Kanalbit 0x22 steuert den Mischerkreis wie erwartet; der ESP braucht dafür nichts außer dem Kanalbyte.
  Mischertakte sind kurz: `1F 25` (alle ≈ 17 s) erwischt sie nur stichprobenartig -> Anzeige „Mischer fährt“ glätten.
  Vorher: bei Speicher < Soll WW-Vorrang (`1D`, Heizkreise aus), Mischer erst nach WW-Ende und warmem Kessel auf.

## Offen (für den Prototyp)
- ~~Antwortverzögerung~~ geklärt: ≤ 1 ms (siehe oben).
- ~~Spalten-Pull-down~~ gemessen 7.12.2026: ≈ 56 kΩ -> 2,2 kΩ vor der Opto-LED reicht; Muster-Kanal nur zur Bestätigung.
- ~~Bitlage 20A/20B~~ geklärt 7.12.2026 (Mischerschema am Dummy, s. u.): 0x40 = 20A, 0x80 = 20B.
- ~~Mischerschema nie mitgeschnitten~~ erledigt 7.12.2026 inkl. Wirkung von Kanal HK B (s. u.).
