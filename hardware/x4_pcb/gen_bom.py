#!/usr/bin/env python3
"""Bestückungsdateien der PCBA-Variante (Oberseite): fab_pcba/bestueckung/x4board_bom.csv + x4board_pos.csv.
Aufruf: python3 gen_bom.py [platine.kicad_pcb] [ausgabeordner]   (Standard: x4board_pcba.kicad_pcb, fab_pcba/bestueckung)

BOM mit Hersteller + Herstellerteilenummer, THT-Teile mit Typ "THT" (selbst löten oder mitbestücken lassen).
Positionsdatei in KiCad-Konvention (mm, Drehung wie im Layout). Je nach Bestückungsservice kann eine Drehkorrektur
einzelner Gehäuse nötig sein: Lage in der Vorschau des Anbieters prüfen (Pin 1 / Kathodenstrich / "+")."""
import csv, os, subprocess, sys, tempfile, collections

PCB = sys.argv[1] if len(sys.argv) > 1 else "x4board_pcba.kicad_pcb"
OUT = sys.argv[2] if len(sys.argv) > 2 else "fab_pcba/bestueckung"

# (Wert, Footprint-Kennung) -> (Beschreibung, Hersteller, Herstellerteilenummer, Gehäuse, Typ, Hinweis)
PARTS = {
    ("100", "0805"):  ("Resistor 100R 1% 0805", "Yageo", "RC0805FR-07100RL", "0805", "SMD", ""),
    ("47", "0805"):   ("Resistor 47R 1% 0805", "Yageo", "RC0805FR-0747RL", "0805", "SMD", ""),
    ("1k", "0805"):   ("Resistor 1k 1% 0805", "Yageo", "RC0805FR-071KL", "0805", "SMD", ""),
    ("4k7", "0805"):  ("Resistor 4.7k 1% 0805", "Yageo", "RC0805FR-074K7L", "0805", "SMD", ""),
    ("100k", "0805"): ("Resistor 100k 1% 0805", "Yageo", "RC0805FR-07100KL", "0805", "SMD", ""),
    ("200k", "0805"): ("Resistor 200k 1% 0805", "Yageo", "RC0805FR-07200KL", "0805", "SMD", ""),
    ("470k", "0805"): ("Resistor 470k 1% 0805", "Yageo", "RC0805FR-07470KL", "0805", "SMD", ""),
    ("100n", "0805"): ("Capacitor 100nF 50V X7R 0805", "Yageo", "CC0805KRX7R9BB104", "0805", "SMD", ""),
    ("10u", "1206"):  ("Capacitor 10uF 25V X7R 1206", "Samsung", "CL31B106KAHNNNE", "1206", "SMD", "X7R required"),
    ("2u2", "1206"):  ("Capacitor 2.2uF 50V X7R 1206", "Samsung", "CL31B225KBHNNNE", "1206", "SMD", "X7R required"),
    ("470u", "CP_Elec"): ("Hybrid polymer aluminium capacitor 470uF 25V, 10x10.2 mm, 125 C / 4000 h", "Panasonic",
                          "EEH-ZK1E471P", "SMD 10x10.2", "SMD", "long life required, no substitute below 105 C / 5000 h"),
    ("1N4148W", "SOD-123"): ("Switching diode 100V 0.3A", "Diodes Inc.", "1N4148W-7-F", "SOD-123", "SMD",
                             "cathode = pad 1 = silkscreen bar"),
    ("BAT54GW", "SOD-123"): ("Schottky diode 30V 0.2A", "Nexperia", "BAT54GWJ", "SOD-123", "SMD",
                             "cathode = pad 1 = silkscreen bar"),
    ("AO3400A", "SOT-23"):  ("N-MOSFET 30V 5.7A", "Alpha & Omega", "AO3400A", "SOT-23", "SMD", ""),
    ("MMBT3904", "SOT-23"): ("NPN transistor 40V 0.2A", "onsemi", "MMBT3904LT1G", "SOT-23", "SMD", ""),
    ("74HC595", "SOIC-16"): ("8-bit shift register", "Nexperia", "74HC595D,118", "SO-16", "SMD", ""),
    ("74HC123", "SOIC-16"): ("Dual retriggerable monostable", "Nexperia", "74HC123D,653", "SO-16", "SMD", ""),
    ("LTV-847S", "SMDIP-16"): ("Quad optocoupler, SMD (gull wing)", "Lite-On", "LTV-847S", "SMD-16 (DIP pitch)", "SMD", ""),
    ("G6K-2F-Y", "G6K"): ("Signal relay DPDT 5V, polarised", "Omron", "G6K-2F-Y DC5", "SMD", "SMD",
                          "coil polarity: pin 1 = +"),
    ("T500mA", "NANO2"): ("Fuse 500mA time-lag 250VAC, 2410", "JDT", "JFC2410-0500TS", "2410", "SMD",
                          "equivalent only if 250 VAC rated and time-lag"),
    ("CU4032K275G2", "VAR_4032"): ("Varistor 275VAC, 4032", "TDK", "B72660M0271K072", "4032", "SMD", "= CU4032K275G2"),
    # THT
    ("IRM-03-5", "IRM-03"): ("AC/DC module 5V 600mA", "Mean Well", "IRM-03-5", "THT module", "THT", "230 V part"),
    ("230V~", "MSTBVA"): ("PCB header 2-pin, 5.08 mm, vertical, 320 V", "Phoenix Contact", "1755736",
                          "MSTBVA 2,5/2-G-5,08", "THT", "= MSTBVA 2,5/ 2-G-5,08; mating plug not included"),
    ("DS18B20", "MCV"): ("PCB header 3-pin, 3.5 mm, vertical", "Phoenix Contact", "1843619",
                         "MCV 1,5/3-G-3,5", "THT", "= MCV 1,5/ 3-G-3,5; mating plug not included"),
    ("IDC26", "IDC-Header_2x13"): ("Box header 2x13, 2.54 mm, right angle", "any", "", "THT 2x13 R/A", "THT",
                                   "shrouded, right angle, key as silkscreen"),
    ("IDC14", "IDC-Header_2x07"): ("Box header 2x7, 2.54 mm, right angle", "any", "", "THT 2x7 R/A", "THT",
                                   "shrouded, right angle, key as silkscreen"),
    ("SOCK22", "PinSocket_1x22"): ("Female header 1x22, 2.54 mm, vertical, gold plated", "any", "", "THT 1x22",
                                   "THT", "for ESP32-S3 DevKit (plugged, not supplied)"),
    ("JP1", "PinHeader_1x02"): ("Pin header 1x2, 2.54 mm, vertical + jumper", "any", "", "THT 1x2", "THT",
                                "fit jumper"),
}


def key(val, fp):
    for k in ("0805", "1206", "SOD-123", "SOT-23", "SOIC-16", "SMDIP-16", "G6K", "CP_Elec", "NANO2", "VAR_4032",
              "IRM-03", "MSTBVA", "MCV", "IDC-Header_2x13", "IDC-Header_2x07", "PinSocket_1x22", "PinHeader_1x02"):
        if k in fp:
            break
    else:
        k = fp
    v = {"IDC-Header_2x13": "IDC26", "IDC-Header_2x07": "IDC14", "PinSocket_1x22": "SOCK22",
         "PinHeader_1x02": "JP1", "MCV": "DS18B20"}.get(k, val)
    return v, k


with tempfile.TemporaryDirectory() as td:
    pos = os.path.join(td, "pos.csv")
    subprocess.run(["kicad-cli", "pcb", "export", "pos", "--format", "csv", "--units", "mm", "--side", "front",
                    "-o", pos, PCB], check=True, capture_output=True)
    rows = list(csv.DictReader(open(pos)))

os.makedirs(OUT, exist_ok=True)
groups = collections.defaultdict(list)
with open(f"{OUT}/x4board_pos.csv", "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["Designator", "Value", "Footprint", "Mid X (mm)", "Mid Y (mm)", "Rotation", "Layer"])
    for r in rows:
        k = key(r["Val"], r["Package"])
        if k not in PARTS:
            sys.exit(f"unbekanntes Teil {k} ({r['Ref']}) - PARTS ergänzen")
        groups[k].append(r["Ref"])
        w.writerow([r["Ref"], r["Val"], r["Package"], f"{float(r['PosX']):.3f}", f"{float(r['PosY']):.3f}",
                    f"{float(r['Rot']) % 360:g}", "Top"])
sk = lambda s: (s[0], int("".join(c for c in s if c.isdigit()) or 0))
with open(f"{OUT}/x4board_bom.csv", "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["Item #", "Designator", "Qty", "Manufacturer", "Mfg Part #", "Description / Value", "Package",
                "Type", "Notes"])
    items = sorted(groups.items(), key=lambda kv: (PARTS[kv[0]][4], sk(sorted(kv[1], key=sk)[0])))
    for i, (k, refs) in enumerate(items, 1):
        desc, man, mpn, pkg, typ, note = PARTS[k]
        w.writerow([i, ",".join(sorted(refs, key=sk)), len(refs), man, mpn, desc, pkg, typ, note])
n = collections.Counter(PARTS[k][4] for k, v in groups.items() for _ in v)
print(f"{OUT}: {len(rows)} Teile ({n['SMD']} SMD, {n['THT']} THT), {len(groups)} Positionen")
