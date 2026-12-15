# Messtabelle X4 (26-pol., 2×13) auf Platine 7458366

**Pin-Zählung:** Pin 1 ist am Dreieck auf dem Wannenstecker markiert (auf dem Foto der Platine rechts unten bei „X4“).
Bei 2×13-Steckern liegen die ungeraden Pins (1, 3, 5 … 25) in einer Reihe, die geraden (2, 4 … 26) in der anderen;
Pin 1 und 2 liegen nebeneinander.

## Schritt 1 – Durchgang, OHNE Strom (Heizung am Hauptschalter aus, Flachkabel X4 abgezogen)
Messen: jeden X4-Pin gegen jeden Kontakt von X1 (Schaltuhr, Kontakt 1–6) und jeden Pin von X3 (langer Stecker für das Bedienelemente-Flachkabel).
Auch Durchgang X4-Pin ↔ X4-Pin notieren (z. B. GND mehrfach belegt).

| X4-Pin | ↔ X1-Kontakt | ↔ X3-Pin | ↔ andere X4-Pins | Bemerkung |
|---|---|---|---|---|
| 1 | | | | |
| 2 | | | | |
| 3 | | | | |
| 4 | | | | |
| 5 | | | | |
| 6 | | | | |
| 7 | | | | |
| 8 | | | | |
| 9 | | | | |
| 10 | | | | |
| 11 | | | | |
| 12 | | | | |
| 13 | | | | |
| 14 | | | | |
| 15 | | | | |
| 16 | | | | |
| 17 | | | | |
| 18 | | | | |
| 19 | | | | |
| 20 | | | | |
| 21 | | | | |
| 22 | | | | |
| 23 | | | | |
| 24 | | | | |
| 25 | | | | |
| 26 | | | | |

Zur Erinnerung, X1 (Schaltuhr): 1 = 7 V AC · 2 = SEL 4/2 · 3 = A (Open Collector) · 4 = 7 V AC · 5 = GND · 6 = B (Open Collector)

X3 (langer Stecker, Flachkabel der Bedienelemente): Polzahl = 16 ,
Pin-1-Markierung: ___ , welche Schalter/Knöpfe hängen daran? ___

## Schritt 2 – Ruhepegel, MIT Strom (Flachkabel X4 gesteckt, Schaltuhr gesteckt)
Messen gegen GND (= X1 Kontakt 5 bzw. der in Schritt 1 gefundene X4-GND-Pin).
**Vorsicht:** Prüfspitzen nicht zwischen benachbarte Pins rutschen lassen. 7-V-AC-Pins nur mit Multimeter (AC) messen.
Oszi-Masse nur an GND.

| X4-Pin | Funktion (aus Schritt 1) | DC [V] | AC [V] | Oszi: statisch / Daten / Puls? | Bemerkung |
|---|---|---|---|---|---|
| 1 | | | | | |
| 2 | | | | | |
| 3 | | | | | |
| 4 | | | | | |
| 5 | | | | | |
| 6 | | | | | |
| 7 | | | | | |
| 8 | | | | | |
| 9 | | | | | |
| 10 | | | | | |
| 11 | | | | | |
| 12 | | | | | |
| 13 | | | | | |
| 14 | | | | | |
| 15 | | | | | |
| 16 | | | | | |
| 17 | | | | | |
| 18 | | | | | |
| 19 | | | | | |
| 20 | | | | | |
| 21 | | | | | |
| 22 | | | | | |
| 23 | | | | | |
| 24 | | | | | |
| 25 | | | | | |
| 26 | | | | | |

Erwartung: A und B ≈ 5 V Ruhe mit kurzen Low-Phasen (Daten alle ≈ 1,7 s), 7 V AC an zwei Pins, GND evtl. mehrfach.

## Schritt 3 – Bedienelemente durchschalten, MIT Strom
Für jedes Bedienelement: alle Stellungen durchgehen und notieren, welche X4-Pins sich ändern und wie
(Schalter: Pegel springt; Drehknopf/Poti: Spannung ändert sich stetig).

### Programmwahlschalter (Stellungen laut Gerät eintragen; C = Fernbedienung)
| Stellung | Pin __ [V] | Pin __ [V] | Pin __ [V] | Pin __ [V] | Pin __ [V] |
|---|---|---|---|---|---|
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| C | | | | | |

### Drehknöpfe / weitere Schalter
| Bedienelement | X4-Pin | Wert/Stellung min | Spannung min [V] | Wert/Stellung mitte | Spannung mitte [V] | Wert/Stellung max | Spannung max [V] |
|---|---|---|---|---|---|---|---|
| | | | | | | | |
| | | | | | | | |
| | | | | | | | |
| | | | | | | | |
| | | | | | | | |
| | | | | | | | |

## Ergebnis (Messung 5.12.2026, Durchgang auf Platine 7458366)
Rohdaten: X3-n -> X4-(27-n) für n = 1..10 und 12..16; Ausnahme X3-11 -> X4-22 (gebrückt mit X3-5).
X2-1 -> X4-13, X2-2 -> X4-14, X2-3 -> X4-16. X1-1 -> X4-8, X1-2 (SEL 4/2) n.c., X1-3 -> X4-10, X1-4 -> X4-7, X1-5 -> X4-5, X1-6 -> X4-9.

| X4-Pin | über | Funktion |
|---|---|---|
| 1, 2, 3, 4, 6 | – | auf dieser Platine nicht belegt |
| 5 | X1-5 | GND (Schaltuhr) |
| 7 | X1-4 | 7 V AC |
| 8 | X1-1 | 7 V AC |
| 9 | X1-6 | Bus B (Open Collector) |
| 10 | X1-3 | Bus A (Open Collector) |
| 11 | X3-16 | Zeile 1: S1 Normal (A) + S4 Programm (B) |
| 12 | X3-15 | Spalte B Bit 0 |
| 13 | X3-14 | Spalte B Bit 1 (+ Pumpenschalter HK A über Diode V, X2-1) |
| 14 | X3-13 | Spalte B Bit 2 (+ Pumpenschalter HK B über Diode V, X2-2) |
| 15 | X3-12 | Spalte B Bit 3 |
| 16 | X2-3 | Zeile 4: gemeinsamer Anschluss Pumpenschalter |
| 17 | X3-10 | Zeile 2: S2 reduziert (A) + S5 Neigung (B) |
| 18 | X3-9 | LED-Versorgung |
| 19 | X3-8 | LED grün, Steuerung |
| 20 | X3-7 | LED rot, Steuerung |
| 21 | X3-6 | LED-Emitter ("LED-Masse"), NICHT mit GND X4-5 verbunden |
| 22 | X3-5 + X3-11 | Zeile 3: S3 Trinkwasser (A) + S6 Niveau (B) |
| 23 | X3-4 | Spalte A Bit 3 |
| 24 | X3-3 | Spalte A Bit 2 |
| 25 | X3-2 | Spalte A Bit 1 |
| 26 | X3-1 | Spalte A Bit 0 |
