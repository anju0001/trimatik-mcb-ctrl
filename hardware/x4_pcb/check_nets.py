#!/usr/bin/env python3
"""Prüft die fertige Platine unabhängig vom Generator gegen esp32_x3_schaltplan.md (v5.3) (Exit 1 bei Abweichung).
Arbeitet nur mit Pad-Verbindungen (welche Pads hängen am selben Netz), nicht mit den Netznamen des Generators."""
import sys
import pcbnew

b = pcbnew.LoadBoard(sys.argv[1] if len(sys.argv) > 1 else "x4board.kicad_pcb")
net = {}
for fp in b.GetFootprints():
    for p in fp.Pads():
        net[f"{fp.GetReference()}.{p.GetNumber()}"] = p.GetNetname() or None
errors = []


def same(*pads):
    ns = {net.get(p, "FEHLT") for p in pads}
    if len(ns) != 1 or None in ns or "FEHLT" in ns:
        errors.append("nicht verbunden: " + ", ".join(f"{p}={net.get(p, 'FEHLT')}" for p in pads))


def diff(a, b_):
    if net.get(a) is not None and net.get(a) == net.get(b_):
        errors.append(f"Kurzschluss: {a} und {b_} ({net.get(a)})")


def gnd(*pads):
    same("PS1.14", *pads)


# DevKit-Pins (Pinbelegung ESP32-S3-DevKitC-1: linke Reihe J1, rechte Reihe J3)
LEFT = ["3V3", "3V3", "RST", "4", "5", "6", "7", "15", "16", "17", "18", "8", "3", "46", "9", "10", "11", "12", "13",
        "14", "5V", "G"]
RIGHT = ["G", "43", "44", "1", "2", "42", "41", "40", "39", "38", "37", "36", "35", "0", "45", "48", "47", "21", "20",
         "19", "G", "G"]
IO = {}
for i, n in enumerate(LEFT):
    IO.setdefault(n, []).append(f"XL.{i + 1}")
for i, n in enumerate(RIGHT):
    IO.setdefault(n, []).append(f"XR.{i + 1}")
io = lambda n: IO[n][0]
gnd(*IO["G"])
same(*IO["3V3"]); V33 = io("3V3")
V5 = "PS1.16"
same(V5, io("5V"))
for unused in ("44", "46", "37", "36", "35"):   # 44 = U0RXD (USB-UART-Brücke)
    if net.get(io(unused)):
        errors.append(f"GPIO{unused} sollte frei sein, hängt an {net[io(unused)]}")

# X4: durchgeschleift / aufgetrennt
SPLIT = {9, 10, 12, 13, 14, 15, 23, 24, 25, 26}
for pin in range(1, 27):
    if pin in SPLIT:
        diff(f"J1.{pin}", f"J2.{pin}")
    else:
        same(f"J1.{pin}", f"J2.{pin}")
gnd("J1.5")
# Relais: K1 = 26 + 25, K2 = 24 + 23, K3 = 12 + 13, K4 = 14 + 15, K5 = 10 + 9.
# Ruhekontakt verbindet J1 und J2 (Bypass); Arbeitskontakt (NO) führt zum ESP-Treiber der CPU-Seite (bzw. bei B zur Uhr).
# Kontakt A: COM 3, NC 2, NO 4; Kontakt B: COM 6, NC 7, NO 5. Rückgabe: Netz am NO-Kontakt.
NO = {}
for k, (pa, pb) in {"K1": (26, 25), "K2": (24, 23), "K3": (12, 13), "K4": (14, 15), "K5": (10, 9)}.items():
    for com, nc, no, x in ((f"{k}.3", f"{k}.2", f"{k}.4", pa), (f"{k}.6", f"{k}.7", f"{k}.5", pb)):
        ends = {net.get(com), net.get(nc)}
        if ends != {net.get(f"J1.{x}"), net.get(f"J2.{x}")} or None in ends:
            errors.append(f"{k}: Kontakt für X4-{x} falsch ({com}={net.get(com)}, {nc}={net.get(nc)})")
        # Bus B: COM an der Schaltuhr (J2), sonst COM an der CPU (J1)
        want = f"J2.{x}" if x == 9 else f"J1.{x}"
        if net.get(com) != net.get(want):
            errors.append(f"{k}: COM für X4-{x} nicht an {want}")
        if net.get(no) is None or net.get(no) in ends:
            errors.append(f"{k}: NO für X4-{x} nicht als eigenes Netz angeschlossen")
        NO[x] = no
    same(f"{k}.1", "JP1.2")            # Spule + hinter dem Bypass-Jumper
    same(f"{k}.8", "Q1.3")             # Spule - am Drain von Q1
same("JP1.1", V5)
same("D1.1", "JP1.2"); same("D1.2", "Q1.3")  # Freilauf
same("Q1.2", "Q4.3"); gnd("Q4.2")      # Q1 (PWM) über Q4 (Watchdog) nach GND
same("Q1.1", "R1.2", "R2.1"); gnd("R2.2")
same("R1.1", io("38"))
# Watchdog U6 (74HC123, Monoflop 1): 1A GND, 1B RCLK, 1/CLR EN, 1Q -> Q4, 1/Q -> /OE, Rext/Cext
same("U6.2", io("45")); gnd("U6.1", "U6.8", "U6.9", "U6.10", "U6.11"); same("U6.3", io("RST"))
same("U6.13", "Q4.1", "R42.1"); gnd("R42.2"); same("U6.16", V33)
same("U6.15", "R43.2", "C11.1"); same("R43.1", V33); same("U6.14", "C11.2")
same(io("45"), "R9.1"); gnd("R9.2")

# Bus-Brücke: Sender nur über NO-Kontakte. BC547 (TO-92): 1 C, 2 B, 3 E; MMBT3904 (SOT-23): 1 B, 2 E, 3 C
fps = {f.GetReference(): f.GetFPID().GetLibItemName().wx_str() for f in b.GetFootprints()}
CBE = ("3", "1", "2") if "SOT-23" in fps["Q2"] else ("1", "2", "3")
QC, QB, QE = CBE
same(io("17"), "R3.1"); same("R3.2", f"Q2.{QB}", "R4.1"); gnd("R4.2", f"Q2.{QE}"); same(f"Q2.{QC}", NO[10])
same(io("21"), "R5.1"); same("R5.2", f"Q3.{QB}", "R6.1"); gnd("R6.2", f"Q3.{QE}"); same(f"Q3.{QC}", NO[9])
same("R7.1", V5); same("R7.2", NO[9])
same("D3.2", V5); same("D3.1", "R8.1"); same("R8.2", "J2.10")


def divider(line_pad, gpio):
    """line -> 100k -> GPIO, GPIO -> 200k -> GND (Widerstände über die Pads gesucht)."""
    g = net[io(gpio)]
    r1 = [r for r in ("R%d" % i for i in range(10, 42, 2)) if {net.get(r + ".1"), net.get(r + ".2")} == {net[line_pad], g}]
    r2 = [r for r in ("R%d" % i for i in range(11, 42, 2)) if {net.get(r + ".1"), net.get(r + ".2")} == {g, net["PS1.14"]}]
    if len(r1) != 1 or len(r2) != 1:
        errors.append(f"Teiler {line_pad} -> GPIO{gpio}: 100k {r1}, 200k {r2}")


for pin, g in ((16, "4"), (22, "5"), (11, "6"), (17, "7"), (26, "1"), (25, "2"), (24, "42"), (23, "41"),
               (12, "15"), (13, "13"), (14, "40"), (15, "39"), (10, "47"), (19, "8"), (20, "18")):
    divider(f"J2.{pin}", g)
divider("J1.9", "16")

# 595-Kette
same(io("11"), "U2.14"); same("U2.9", "U3.14"); same("U3.9", "U4.14"); same("U4.9", "U5.14")
for u in ("U2", "U3", "U4", "U5"):
    same(io("12"), f"{u}.11"); same(io("45"), f"{u}.12"); same("U6.4", f"{u}.13")
    same(V33, f"{u}.16", f"{u}.10"); gnd(f"{u}.8")
Q = {0: 15, 1: 1, 2: 2, 3: 3, 4: 4, 5: 5, 6: 6, 7: 7}
COL_A = {0: 26, 1: 25, 2: 24, 3: 23}
COL_B = {0: 12, 1: 13, 2: 14, 3: 15}
# (OK, Zeile X4, 595, [(Kanal, Q, Spalte X4)])
OKS = [("OK1", 11, "U2", [(k, k - 1, COL_A[k - 1]) for k in range(1, 5)]),
       ("OK2", 11, "U2", [(k, k + 3, COL_B[k - 1]) for k in range(1, 5)]),
       ("OK3", 17, "U3", [(k, k - 1, COL_A[k - 1]) for k in range(1, 5)]),
       ("OK4", 17, "U3", [(k, k + 3, COL_B[k - 1]) for k in range(1, 5)]),
       ("OK5", 22, "U4", [(k, k - 1, COL_A[k - 1]) for k in range(1, 5)]),
       ("OK6", 22, "U4", [(k, k + 3, COL_B[k - 1]) for k in range(1, 5)]),
       ("OK7", 16, "U5", [(1, 1, 13), (2, 2, 14)])]
pairs = 0
for ok, row, u, chans in OKS:
    for k, q, col in chans:
        same(f"{ok}.{18 - 2 * k}", f"J1.{row}")                       # Kollektor an der Zeile
        gnd(f"{ok}.{2 * k}")                                          # LED-Kathode
        # Anode -> 2k2 -> 595 Qq
        rs = [r for r in ("R%d" % i for i in range(50, 76))
              if {net.get(r + ".1"), net.get(r + ".2")} == {net.get(f"{ok}.{2 * k - 1}"), net.get(f"{u}.{Q[q]}")}]
        # Emitter -> 1N4148 (Anode) -> Kathode am NO-Kontakt der Spalte (nur bei angezogenem Relais an J1)
        ds = [d for d in ("D%d" % i for i in range(10, 36))
              if net.get(d + ".2") == net.get(f"{ok}.{17 - 2 * k}") and net.get(d + ".1") == net.get(NO[col])]
        if len(rs) != 1 or len(ds) != 1:
            errors.append(f"{ok} Kanal {k}: Vorwiderstand {rs}, Diode {ds}")
        else:
            pairs += 1
if pairs != 26:
    errors.append(f"nur {pairs} von 26 Koppelpunkten richtig")

# Display J3 (2x7): 1 3V3, 2 GND, 3 SCK, 4 GND, 5 MOSI, 6 CS, 7 DC, 8 BUSY, 9 EN, 10 GND, 11 SDA, 12 SCL, 13 GND, 14 INT
same("J3.1", V33); gnd("J3.2", "J3.4", "J3.10", "J3.13"); same("J3.14", io("3"))   # Touch-INT
same("J3.3", "R44.2"); same("R44.1", io("12")); same("J3.5", "R45.2"); same("R45.1", io("11"))   # 47 Ω
diff("J3.3", "XL.18"); diff("J3.5", "XL.17")
same("J3.6", io("10")); same("J3.7", io("9")); same("J3.8", io("14"))
same("J3.9", io("RST")); same("J3.11", io("43")); same("J3.12", io("0"))   # SDA 43, SCL 0

# 1-Wire DS18B20 (J4/J5 parallel): 1 3V3, 2 DQ, 3 GND; 4k7 DQ -> 3V3, 100 Ω DQ -> IO20
# 3V3 zu den Fühlern über R76 47 Ω (+ C13 100n), DQ mit Klemmdioden D37 (-> 3V3) / D38 (GND ->)
same("J4.1", "J5.1", "R76.2", "C13.1"); same("R76.1", V33); diff("J4.1", V33); gnd("J4.3", "J5.3", "C13.2")
same("J4.2", "J5.2", "R46.1", "R47.2", "D37.2", "D38.1"); same("R46.2", V33, "D37.1"); gnd("D38.2")
same("R47.1", io("20")); diff("J4.2", io("20"))
# Rücklesen A zur CPU: J1-10 über Teiler 100k/200k an IO48
same("R79.1", "J1.10"); same("R79.2", "R80.1", io("48")); gnd("R80.2")
# Rücklesen der 595-Kette: QH' von U5 über R78 1k an IO19
same("U5.9", "R78.1"); same("R78.2", io("19"))
# Watchdog-Schottky parallel zu Rext, Bus-B-Pull-up 100k hinter D3
same("D36.1", V33, "R43.1"); same("D36.2", "R43.2", "U6.15"); same("R77.1", "R8.1", "D3.1"); same("R77.2", "J2.9")

# Netzteil
same("X1.2", "F1.2"); same("F1.1", "PS1.1", "RV1.1"); same("X1.1", "PS1.3", "RV1.2")
diff("PS1.1", "PS1.3")
same("C1.1", V5); gnd("C1.2"); same("C2.1", V33); gnd("C2.2")

print("\n".join(errors) if errors else "")
print("Netzliste OK" if not errors else f"Netzliste FEHLER ({len(errors)})")
sys.exit(1 if errors else 0)
