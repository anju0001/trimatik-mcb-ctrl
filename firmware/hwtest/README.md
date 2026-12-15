# Hardware-Test X4-Board v2.3 (automatisch)

Erster Test der bestückten Platine, **bevor** Netzteil PS1, X1 und J1–J5 eingelötet sind. Der ESP führt die Messungen aus
(`src/main.cpp`), der PC steuert und bewertet (`hwtest.py`). Von Hand bleiben nur Drahtbrücken, Zuhören und wenige
Multimeter-Messungen. Pinbelegung aus `../x4esp/src/config.h`.

## Voraussetzungen
- DevKit-Buchsenleisten eingelötet, DevKit gesteckt.
- **JP1 gebrückt** (Jumper oder Draht), sonst bekommen die Relais keine Spannung.
- **5 V extern** an JP1 Stift 1, GND an J5 **rechtes** Pad (Draufsicht, Vorderkante vorn; Aufdruck unten ist
  seitenverkehrt). Die IN-OUT-Brücke des Klons bleibt offen: Der UART-USB gibt dann keine 5 V an den 5V-Pin
  (das DevKit allein läuft trotzdem), USB darf parallel stecken.
- USB nur am UART-Anschluss (Daten). Den nativen USB-Anschluss nie stecken.

## Bedienung
```
cd firmware/hwtest
~/.platformio/penv/bin/pio run -t upload                    # Dienst vorher stoppen
~/.platformio/penv/bin/python hwtest.py serve &              # hält den Port, Log in messungen/hwtest/
~/.platformio/penv/bin/python hwtest.py check auto           # oder einzelne Schritte
~/.platformio/penv/bin/python hwtest.py cmd lv               # Rohbefehl
~/.platformio/penv/bin/python hwtest.py stop
```

## Prüfablauf
| Phase | Handgriff | Schritt | Prüft |
|---|---|---|---|
| 0 stromlos | Multimeter | – | 5 V und 3V3 gegen GND kein Kurzschluss; J1-n ↔ J2-n Durchgang für alle 26 Pins (Relais in Ruhe) |
| 1 nur USB | – | `info` | Klon N16R8 (16 MB Flash, 8 MB PSRAM) |
| | – | `ruhe` | Ruhepegel; K5 in Ruhe (IO48/IO47 über NC und R8) |
| | – | `rb` | 595-Kette über QH' (IO19), 36 Muster |
| | Klicken hören | `k5`, `aus` | Relais ziehen an, K5 trennt A und B (IO48, IO16) |
| | – | `wd` | Watchdog U6/Q4 wirft die Relais nach ≈ 0,47 s ab |
| | – | `sweep` | Halte- und Anzugsschwelle der Relais (PWM-Reserve) |
| | – | `wifi` | Antenne/WLAN |
| 2 Brücken | J1-n ↔ J2-n für n = 9, 10 | `uart` | Bus-Brücke: beide Sender, beide Empfänger, Echo IO48 |
| | zusätzlich n = 12–15, 23–26 und 5 V (JP1 Stift 1) an J1-11 | `mx` | Koppelpunkte der Zeile 11, K1–K4 (NO), Spalten-Teiler |
| | 5-V-Draht nacheinander an J1-17, J1-22, J1-16 | `mx` | restliche Koppelpunkte (insgesamt 26) |
| 3 optional | 5 V an J1-19 bzw. J1-20 | `lv` | LED-Leitungen |
| | Jumper JP1 ab, mA-Meter dazwischen | `cmd relay 1`, `cmd hold <n>` | Spulenstrom |

Ein 1:1-Flachkabel J1 ↔ J2 ersetzt alle Brücken der Phase 2.

