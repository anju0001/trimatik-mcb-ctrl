# Schaltermatrix X3 (16-pol., Bedienelemente-Flachkabel)

6 Stufenschalter mit je 16 Stellungen, keine Potis, X3 ohne GND.
16 Stellungen = 4 Bit -> vermutlich **kodierte Drehschalter** (Hex/BCD): je Schalter ein gemeinsamer Anschluss
und 4 Bit-Kontakte. Erwartete Matrix: 6 Schalter-Pins (gemeinsamer Anschluss, vom 80C52 nacheinander aktiviert)
+ 4 Bit-Pins (für alle Schalter parallel, vom 80C52 gelesen) = 10 von 16 X3-Pins. Rest (6): u. a. 2 LEDs (2–4 Pins), übrige herausfinden.
Damit sich die Schalter nicht gegenseitig stören, braucht so eine Matrix Dioden (je Bit-Kontakt) – nachsehen.

Messung OHNE Strom, Flachkabel abgezogen, Durchgangsprüfer; bei Dioden Diodentest-Bereich und Richtung notieren.

## Schritt A – Pins zuordnen
1. Die Schalter drehen endlos (kein Anschlag). Für Schritt A die Stellung egal; einen Schalter so lange
   rasten, bis zwischen einem seiner Lötpunkte und möglichst vielen anderen Durchgang besteht.
2. Für jeden X3-Pin notieren, zu welchem Schalter er führt; der Pin, der nur zu EINEM Schalter geht, ist dessen
   gemeinsamer Anschluss; Pins, die zu ALLEN Schaltern gehen, sind die Bit-Leitungen.

| X3-Pin | führt zu Schalter(n) | vermutete Rolle (gemeinsam / Bit / anderes) |
|---|---|---|
| 1 | | |
| 2 | | |
| 3 | | |
| 4 | | |
| 5 | | |
| 6 | | |
| 7 | | |
| 8 | | |
| 9 | | |
| 10 | | |
| 11 | | |
| 12 | | |
| 13 | | |
| 14 | | |
| 15 | | |
| 16 | | |

Dioden auf der Schalterplatine: ja / nein  ·  Richtung: ___

## Schritt B – Kodierung je Schalter
Je Stellung zwischen dem gemeinsamen Pin und jedem der 4 Bit-Pins messen: 1 = Durchgang, 0 = offen.
Schalter drehen endlos -> Stellung 0 = frei gewählter Startpunkt (am besten eine markante Aufdruck-Stellung),
dann jeweils EINE Raste weiter (immer gleiche Richtung) bis die Startstellung wieder erreicht ist (16 Rasten).
„Stellung“ = Rasten ab Start. Die echte Nummerierung ergibt sich danach aus dem Bitmuster
(alle Kontakte offen = vermutlich 0 bzw. alle geschlossen = 15).
„Aufdruck“ = was am Knopf bei dieser Stellung steht (z. B. Temperatur oder Programmsymbol).

### Schalter 1: ______________________   gemeinsamer Pin: X3-__   Bit-Pins: a=X3-__ b=X3-__ c=X3-__ d=X3-__
| Stellung | Aufdruck | a | b | c | d |
|---|---|---|---|---|---|
| 0 | | | | | |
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

### Schalter 2: ______________________   gemeinsamer Pin: X3-__   Bit-Pins: a=X3-__ b=X3-__ c=X3-__ d=X3-__
| Stellung | Aufdruck | a | b | c | d |
|---|---|---|---|---|---|
| 0 | | | | | |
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

### Schalter 3: ______________________   gemeinsamer Pin: X3-__   Bit-Pins: a=X3-__ b=X3-__ c=X3-__ d=X3-__
| Stellung | Aufdruck | a | b | c | d |
|---|---|---|---|---|---|
| 0 | | | | | |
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

### Schalter 4: ______________________   gemeinsamer Pin: X3-__   Bit-Pins: a=X3-__ b=X3-__ c=X3-__ d=X3-__
| Stellung | Aufdruck | a | b | c | d |
|---|---|---|---|---|---|
| 0 | | | | | |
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

### Schalter 5: ______________________   gemeinsamer Pin: X3-__   Bit-Pins: a=X3-__ b=X3-__ c=X3-__ d=X3-__
| Stellung | Aufdruck | a | b | c | d |
|---|---|---|---|---|---|
| 0 | | | | | |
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

### Schalter 6: ______________________   gemeinsamer Pin: X3-__   Bit-Pins: a=X3-__ b=X3-__ c=X3-__ d=X3-__
| Stellung | Aufdruck | a | b | c | d |
|---|---|---|---|---|---|
| 0 | | | | | |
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

## LEDs (2 Stück auf der Schalterplatine)
Im Diodentest-Bereich messen (LED leuchtet dabei oft schwach -> zeigt die richtige Polung).
Mögliche Varianten: je LED 2 eigene Pins (= 4 Pins), gemeinsame Anode/Kathode (= 3 Pins), oder
LEDs hängen an Matrixleitungen (dann evtl. nur 1 eigener Pin je LED).

| LED | Bedeutung (Aufdruck/Symbol) | Farbe | Anode an X3-Pin | Kathode an X3-Pin |
|---|---|---|---|---|
| 1 | Absenk-/Abschaltbetrieb | grün | | |
| 2 | Warmwasseraufbereitung | rot | | |

## Auswertung (wird danach ausgefüllt)
- Schalter-Pins (gemeinsam): 
- Bit-Pins: 
- übrige X3-Pins: 
- Kodierung (binär / Gray / BCD / invertiert): 
- Zuordnung Stellung -> Wert je Schalter: 
