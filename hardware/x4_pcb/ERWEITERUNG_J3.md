# J3 als Erweiterungsanschluss

J3 ist der **Erweiterungsanschluss** des X4-Boards: I2C-Teile, z. B. eine batteriegepufferte Uhr (RTC), und bei Bedarf ein Display hängen
gemeinsam daran. An der Belegung ändert sich nichts, das
geht also schon mit der Platine v2.3.

| Stand | |
|---|---|
| RTC-Modul DS3231 an J3 | an v2.3 aufgebaut und an einer Test-Regelung geprüft (18.12.2026), Firmware erkennt es selbst |
| Display an J3 | Anschluss vorhanden, kein Bedarf mehr und keine Firmware; Pull Requests willkommen |
| Erweiterungsplatine 143 × 60 mm | **Konzept**, noch nicht gezeichnet |

## Belegung (Wannenstecker 2 × 7, Ader n = Pin n)

| Pin | Signal | Für Erweiterungen |
|---|---|---|
| 1 | 3V3 | Versorgung, **nur 3,3 V**; auf J3 gibt es keine 5 V |
| 2, 4, 10, 13 | GND | |
| 11 | SDA (IO43) | **I2C, frei mitbenutzbar** |
| 12 | SCL (IO0) | **I2C, frei mitbenutzbar** |
| 3, 5 | SCK (IO12), MOSI (IO11), je 47 Ω | nur mit `hw::spiLock()`: dieselben Leitungen gehen an die Schieberegister 74HC595 |
| 6, 7, 8 | CS (IO10), D/C (IO9), BUSY (IO14) | Display; ohne Display frei, nur 3,3 V, ohne Schutzbeschaltung |
| 9 | RST (EN) | Reset des ESP32 und des Displays, **nie von einer Erweiterung auf Low ziehen** |
| 14 | INT (IO3) | Touch; ohne Display frei. Strapping-Pin, beim Einschalten nicht fest beschalten |

## Regeln für I2C-Teile
- **3,3 V**, auch die Pull-ups. Pull-ups nach 5 V beschädigen den ESP32.
- **SCL liegt an IO0 und muss beim Einschalten HIGH sein**, sonst startet der ESP32 im Download-Modus. Kein Pull-down und
  kein Teil, das SCL beim Einschalten festhält. Startet der ESP nicht, bleibt die Regelung im Originalzustand.
- **Pull-ups:** Viele Module bringen eigene mit, sie liegen alle parallel. Zusammen nicht unter ≈ 1,1 kΩ (3 mA bei 3,3 V),
  überzählige auslöten. Der Display-Adapter hat 10 kΩ.
- **Takt** 100 kHz, Kabel kurz halten.
- **Strom:** Die 3,3 V kommen vom Spannungsregler des DevKit. Für alle Erweiterungen zusammen ≤ 50 mA einplanen (vorsichtiger
  Richtwert, nicht gemessen). Nichts mit Relais, Motoren oder Heizung.
- **Nur Kleinspannung.** Keine 230 V auf einer Erweiterung.
- **Jede Adresse nur einmal:**

| Adresse | Teil | Stand |
|---|---|---|
| 0x38 | Touch FT6336U (Display) | für ein Display freihalten, keine Firmware |
| 0x68 | RTC DS3231 | belegt, Firmware vorhanden |
| 0x57 | EEPROM auf manchen DS3231-Modulen | ungenutzt, stört nicht |

Andere I2C-Teile lassen sich anschließen, brauchen aber jeweils eigene Unterstützung in der Firmware.

## Mehrere Teile an einem Kabel
Auf das 14-polige Flachkabel lassen sich weitere Pfostenbuchsen 2 × 7 pressen, immer mit Pin 1 an der markierten Ader.
So hängen RTC-Modul, bei Bedarf ein Display-Adapter und später die Erweiterungsplatine an einem Kabel.

**RTC-Modul „DS3231 For Pi“** (Anschlüsse `+ D C NC −`):

| Modul | + | D | C | NC | − |
|---|---|---|---|---|---|
| J3 | 1 | 11 | 12 | frei | 2 |

Beim Einschalten übernimmt die Firmware die Zeit aus der RTC, noch bevor das WLAN steht, und stellt sie bei jeder
Zeitsynchronisation nach. Vorher prüfen, ob das Modul eine **Ladeschaltung** hat: Eine CR2032 darf nicht geladen werden.

## Erweiterungsplatine im oberen Einschub (Konzept)
Über dem Einschub des X4-Boards ist ein weiterer frei: **gleiche Breite, aber nur 60 mm tief.**

| | |
|---|---|
| Größe | **143 × 60 mm**, 1,6 mm dick |
| Führungsschienen | links und rechts je 5 mm ohne Bauteile und Kupfer, wie beim X4-Board |
| Anschluss | Wannenstecker **identisch zu J3** (2 × 7, gewinkelt, gleiche Belegung) an der Hinterkante |
| Verbindung | 14-poliges Flachkabel 1:1, Pin n auf Pin n |
| Vorgesehen | RTC DS3231SN mit CR2032-Halter; freie I2C-Steckplätze (3V3, GND, SDA, SCL) |
| I2C-Pull-ups | nur einmal auf der Platine und abtrennbar (Lötbrücke) |
| Adressen | RTC abtrennbar, falls schon eine am Bus hängt |

Unter dem Einschub liegt hinten links der 230-V-Bereich des X4-Boards (X1, F1, RV1, PS1). Darüber auf der Unterseite der
Erweiterungsplatine kein Kupfer und keine Lötstellen, dazu Isolierfolie; der Stecker sitzt rechts davon. Das
Flachkabel nicht über den 230-V-Bereich führen.

**Vor dem Zeichnen nachmessen:**
1. Lichte Höhe zwischen den beiden Einschüben (DevKit auf Buchsenleisten und die Stecker stehen nach oben) und über dem oberen Einschub.
2. Lage der 60 mm: Schließt die Platine hinten mit dem X4-Board ab oder vorne? Davon hängen Kabelweg und Kabellänge ab.
3. Genaue Breite und Nut des oberen Einschubs.
4. Platz für das Flachkabel hinter beiden Platinen.
