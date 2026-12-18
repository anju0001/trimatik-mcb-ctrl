#!/usr/bin/env python3
"""
ESP32-S3 X4-Board (Schaltplan v5.3, esp32_x3_schaltplan.md): Trimatik-MC/B, ESP zwischen CPU-Board (J1) und X4 (J2).

Zwei Stufen (System-Python mit KiCad 9 / pcbnew):
  python3 gen_pcb.py place    -> x4board_place.kicad_pcb (ohne Leiterbahnen) + x4board.dsn
  (Freerouting)               -> x4board.ses
  python3 gen_pcb.py finish   -> x4board.kicad_pcb (Routing + Masseflächen)

Koordinaten in mm, Ursprung oben links, y nach unten. Die .kicad_pcb nie von Hand ändern.
"""
import math
import os
import sys
import pcbnew
from pcbnew import VECTOR2I_MM as P, FromMM as mm

HERE = os.path.dirname(os.path.abspath(__file__))
# Variante: X4_VARIANT=pcba -> SMD-Teile 0805 / SOD-123 (Standardteile, für einen Bestückungsservice)
PCBA = os.environ.get("X4_VARIANT", "") == "pcba"
NAME = "x4board_pcba" if PCBA else "x4board"
PLACE = os.path.join(HERE, NAME + "_place.kicad_pcb")
OUT = os.path.join(HERE, NAME + ".kicad_pcb")
DSN = os.path.join(HERE, NAME + ".dsn")
SES = os.path.join(HERE, NAME + ".ses")
LIB = "/usr/share/kicad/footprints/"

# Versionsaufdruck (Unterseite). Bei JEDER Änderung hochzählen! Die erste gefertigte v2.3 trägt fälschlich den Aufdruck "v2.2".
BOARD_VERSION = "v2.4"
W, H = 143.0, 100.0       # Einschub in der Trimatik: B 143 (max. 143,5, Dummy 6.12.) x A 100 mm (y = 0 hinten)
RAIL = 5.0                 # links/rechts je 5 mm ohne Bauteile und Kupfer (Schiene 4 mm + 1 mm Reserve)

# ---------------- DevKit (Klon ESP32-S3-DevKitC-1 N16R8) ----------------
# Klon nachgemessen 7.12.: Board 28 x 57,15 mm + Antennenüberstand ≈ 6 mm, Stiftreihen 25,1-25,2 mm auseinander
# (nicht 25,4!), 2 x 22 Pins (Rand je (57,15 - 21 x 2,54) / 2 ≈ 1,9 mm über die äußeren Pins hinaus), Pin 1 (3V3 bzw. GND) an der Antennenseite. Antenne steht über die VORDERKANTE (y = H) hinaus,
# DevKit dafür um 180° gedreht: seine J1-Reihe (3V3, RST, 4 …) liegt rechts, die J3-Reihe (G, TX, RX …) links.
DK_ROW = 25.15            # gemessen 25,1-25,2
DK_LEN, DK_ANT, DK_W = 57.15, 6.0, 28.0
DK_XL = W - RAIL - 2.1     # J1-Reihe des DevKit (3V3, 3V3, RST, 4, 5, ...), rechts
DK_XR = DK_XL - DK_ROW     # J3-Reihe des DevKit (GND, TX, RX, 1, 2, ...), links
DK_Y1 = H - 2.0            # Pin 1 knapp an der Vorderkante, Pins laufen nach hinten
DK_LEFT = ["P3V3", "P3V3", "EN", "IO4", "IO5", "IO6", "IO7", "IO15", "IO16", "IO17", "IO18", "IO8", "IO3", None,
           "IO9", "IO10", "IO11", "IO12", "IO13", "IO14", "P5V", "GND"]
DK_RIGHT = ["GND", "IO43", None, "IO1", "IO2", "IO42", "IO41", "IO40", "IO39", "IO38", None, None, None, "IO0",
            "IO45", "IO48", "IO47", "IO21", "IO20", "IO19", "GND", "GND"]
# IO20 = 1-Wire (DS18B20 Vor-/Rücklauf an J4/J5; nativer USB unbenutzt, Flashen über den UART-USB, dann OTA).
# IO44 (U0RXD) frei: wird von der USB-UART-Brücke des DevKit getrieben. IO48 = Rücklesen J1-10 (Teiler R79/R80; RGB-LED des Klons flackert dabei).
# IO0 = Touch-SCL (Pull-up auf dem Adapter hält den Strapping-Pin beim Booten HIGH),
# IO45 = RCLK mit 100k nach GND (Strapping: LOW beim Booten = VDD_SPI 3,3 V).
DK_LEFT_NAMES = ["3V3", "3V3", "RST", "4", "5", "6", "7", "15", "16", "17", "18", "8", "3", "46", "9", "10", "11",
                 "12", "13", "14", "5V", "G"]
DK_RIGHT_NAMES = ["G", "TX", "RX", "1", "2", "42", "41", "40", "39", "38", "37", "36", "35", "0", "45", "48", "47",
                  "21", "20", "19", "G", "G"]

# ---------------- X4-Stecker J1 (CPU) / J2 (Platine): Pin = X4-Pin ----------------
THROUGH = {1: "X4_1", 2: "X4_2", 3: "X4_3", 4: "X4_4", 5: "GND", 6: "X4_6", 7: "AC7", 8: "AC8", 11: "Z11",
           16: "Z16", 17: "Z17", 18: "LEDV", 19: "LEDG", 20: "LEDR", 21: "LEDE", 22: "Z22"}
SPLIT = {9: "BUS_B", 10: "BUS_A", 12: "B0", 13: "B1", 14: "B2", 15: "B3", 23: "A3", 24: "A2", 25: "A1", 26: "A0"}


def x4net(side, pin):
    """side 'C' = J1 (CPU-Seite), 'P' = J2 (Platinenseite)."""
    return THROUGH[pin] if pin in THROUGH else side + SPLIT[pin]


# Relais (Axicom IM, Draufsicht): Spule 1 = +, 8 = -; Kontakt A: COM 3, NC 2, NO 4; Kontakt B: COM 6, NC 7, NO 5.
# COM -> J1 (CPU), NC -> J2 (Platine), NO -> ESP-Treiber ("E"-Netze: Optokoppler-Dioden bzw. Bus-Sender).
# Ruhezustand = Bypass, und dann hängt KEIN Treiber des ESP an der Originalleitung (Review C1).
# Ausnahme Bus B (K5 Kontakt B): COM = Schaltuhr-Seite (J2-9), NC = CPU (J1-9), NO = Sender zur Schaltuhr (Q3).
RELAYS = [("K1", "A0", "A1"), ("K2", "A2", "A3"), ("K3", "B0", "B1"), ("K4", "B2", "B3"), ("K5", "BUS_A", "BUS_B")]

# Teiler 100k/200k (Review C2: stromlos nur ≈ 100 kΩ Last statt 7,5 kΩ): (Leitung, GPIO)
DIVIDERS = [("Z16", "IO4"), ("Z22", "IO5"), ("Z11", "IO6"), ("Z17", "IO7"),
            ("PA0", "IO1"), ("PA1", "IO2"), ("PA2", "IO42"), ("PA3", "IO41"),
            ("PB0", "IO15"), ("PB1", "IO13"), ("PB2", "IO40"), ("PB3", "IO39"),
            ("CBUS_B", "IO16"), ("PBUS_A", "IO47"), ("LEDG", "IO8"), ("LEDR", "IO18")]
R_DIV, R_OK = 10, 50       # erste Nummer der Teiler (R10 …) bzw. der 1k-Vorwiderstände der Opto-LEDs (R50 …)

# 595: Q0 = 15, Q1..Q7 = 1..7
Q595 = {0: "15", 1: "1", 2: "2", 3: "3", 4: "4", 5: "5", 6: "6", 7: "7"}
# Optokoppler-Zeilen: (595, [(OK, Zeile, Spaltenseite, [(Kanal, Q, Bit)])])
OK_ROWS = [
    ("U2", [("OK1", "Z11", "A", [(1, 0, 0), (2, 1, 1), (3, 2, 2), (4, 3, 3)]),
            ("OK2", "Z11", "B", [(1, 4, 0), (2, 5, 1), (3, 6, 2), (4, 7, 3)])]),
    ("U3", [("OK3", "Z17", "A", [(1, 0, 0), (2, 1, 1), (3, 2, 2), (4, 3, 3)]),
            ("OK4", "Z17", "B", [(1, 4, 0), (2, 5, 1), (3, 6, 2), (4, 7, 3)])]),
    ("U4", [("OK5", "Z22", "A", [(1, 0, 0), (2, 1, 1), (3, 2, 2), (4, 3, 3)]),
            ("OK6", "Z22", "B", [(1, 4, 0), (2, 5, 1), (3, 6, 2), (4, 7, 3)])]),
    ("U5", [("OK7", "Z16", "B", [(1, 1, 1), (2, 2, 2)])]),      # Pumpen HK A (B1), HK B (B2)
]
SER_IN = {"U2": "MOSI", "U3": "SER3", "U4": "SER4", "U5": "SER5"}
SER_OUT = {"U2": "SER3", "U3": "SER4", "U4": "SER5", "U5": None}

AC_NETS = ("L", "LF", "N", "ACNC", "ACNC5")
POWER_NETS = ("P5V", "P3V3", "RELN", "RELP", "RELM")


def build_netlist():
    """Soll-Belegung je Bauteil: {ref: {pad: net}}. Platzierung kommt separat."""
    C = {}
    # Stecker
    C["J1"] = {str(p): x4net("C", p) for p in range(1, 27)}
    C["J2"] = {str(p): x4net("P", p) for p in range(1, 27)}
    # Relais
    for ref, a, b in RELAYS:
        C[ref] = {"1": "RELP", "8": "RELN", "3": "C" + a, "2": "P" + a, "4": "E" + a,
                  "6": "C" + b, "7": "P" + b, "5": "E" + b}
    C["K5"].update({"6": "PBUS_B", "7": "CBUS_B"})              # Bus B: COM Schaltuhr, NC CPU, NO Sender Q3
    C["JP1"] = {"1": "P5V", "2": "RELP"}                        # Jumper gezogen = Relais stromlos = Bypass erzwungen
    C["D1"] = {"1": "RELP", "2": "RELN"}                        # Freilauf (Kathode 1 an +) für alle 5 Spulen
    # Spulenstrom über zwei N-FETs in Reihe: Q1 = PWM der Firmware (IO38, Halten mit ~55 %),
    # Q4 = Hardware-Watchdog U6 (fällt ab, wenn RCLK-Flanken > ≈ 0,5 s ausbleiben)
    C["Q1"] = {"1": "RELG", "2": "RELM", "3": "RELN"}           # AO3400A: 1 G, 2 S, 3 D
    C["R1"] = {"1": "IO38", "2": "RELG"}                        # 100
    C["R2"] = {"1": "RELG", "2": "GND"}                         # 100k
    C["Q4"] = {"1": "WDQ", "2": "GND", "3": "RELM"}
    C["R42"] = {"1": "WDQ", "2": "GND"}                         # 100k (DevKit gezogen: Q4 sicher aus)
    # Watchdog U6 = 74HC123 (Monoflop 1, retriggerbar): B = RCLK (steigende Flanke), A = GND, /CLR = EN (ESP-Reset)
    # 1Q -> Q4 (Relais), 1/Q -> /OE der 595 (Kontakte nur bei laufendem Watchdog). Monoflop 2 unbenutzt (gelöscht).
    C["U6"] = {"1": "GND", "2": "RCLK", "3": "EN", "4": "NOE", "13": "WDQ", "14": "WDC", "15": "WDRC",
               "16": "P3V3", "8": "GND", "9": "GND", "10": "GND", "11": "GND"}
    C["R43"] = {"1": "P3V3", "2": "WDRC"}                       # Rext 470k
    C["C11"] = {"1": "WDRC", "2": "WDC"}                        # Cext 2u2 X7R -> t ≈ 0,45 * R * C ≈ 0,47 s
    # Review 7.12.: Schottky Rext/Cext -> VCC (Datenblatt 74HC123: bei großem Cext Entladung beim Abschalten nicht über
    # die Schutzdiode von Pin 15); kleineres C (2u2 statt 10u) senkt den Strom zusätzlich auf ein Viertel
    C["D36"] = {"1": "P3V3", "2": "WDRC"}                       # BAT43: 1 Kathode an 3V3
    C["C12"] = {"1": "P3V3", "2": "GND"}                        # 100n an U6
    C["R9"] = {"1": "RCLK", "2": "GND"}                         # 100k: IO45 (Strapping) beim Booten LOW, keine Flanke
    # Bus-Brücke: Sender nur über die NO-Kontakte von K5 an der Leitung
    C["Q2"] = {"1": "EBUS_A", "2": "QB1", "3": "GND"}           # BC547: 1 C, 2 B, 3 E  -> A zur CPU
    C["R3"] = {"1": "IO17", "2": "QB1"}                         # 1k
    C["R4"] = {"1": "QB1", "2": "GND"}                          # 100k
    C["Q3"] = {"1": "EBUS_B", "2": "QB2", "3": "GND"}           # -> B zur Schaltuhr
    C["R5"] = {"1": "IO21", "2": "QB2"}                         # 1k
    C["R6"] = {"1": "QB2", "2": "GND"}                          # 100k
    C["R7"] = {"1": "P5V", "2": "EBUS_B"}                       # 4k7 (nur bei angezogenem Relais an der Leitung)
    C["D3"] = {"2": "P5V", "1": "PU10"}                         # Schottky: 2 Anode, 1 Kathode
    C["R8"] = {"1": "PU10", "2": "PBUS_A"}                      # 4k7 (A der Schaltuhr, immer an der Leitung)
    C["R77"] = {"1": "PU10", "2": "PBUS_B"}                     # 100k: B der Uhr definiert während der Relais-Umschaltung
    # Teiler
    for i, (line, gpio) in enumerate(DIVIDERS):
        C[f"R{R_DIV + 2 * i}"] = {"1": line, "2": gpio}         # 100k
        C[f"R{R_DIV + 1 + 2 * i}"] = {"1": gpio, "2": "GND"}    # 200k
    # SPI zum Display über Serienwiderstände (Flachkabel)
    C["R44"] = {"1": "SCK", "2": "SCK_D"}                       # 47
    C["R45"] = {"1": "MOSI", "2": "MOSI_D"}                     # 47
    # 595 + Optokoppler
    rn = R_OK
    dn = 10
    for u, oks in OK_ROWS:
        C[u] = {"8": "GND", "16": "P3V3", "10": "P3V3", "11": "SCK", "12": "RCLK", "13": "NOE", "14": SER_IN[u]}
        C[u]["9"] = SER_OUT[u] or "SERBACK"
        for ok, row, side, chans in oks:
            C[ok] = {}
            for k, q, bit in chans:
                qn = f"{u}Q{q}"
                an = f"{ok}A{k}"
                en = f"{ok}E{k}"
                C[u][Q595[q]] = qn
                C[f"R{rn}"] = {"1": qn, "2": an}                # 1k
                C[ok][str(2 * k - 1)] = an
                C[ok][str(2 * k)] = "GND"
                C[ok][str(18 - 2 * k)] = row                    # Kollektor
                C[ok][str(17 - 2 * k)] = en                     # Emitter
                C[f"D{dn}"] = {"2": en, "1": "E" + side + str(bit)}   # 1N4148: Anode am Emitter, Kathode -> NO -> Spalte J1
                rn += 1
                dn += 1
            if ok == "OK7":
                for k in (3, 4):
                    C[ok][str(2 * k)] = "GND"
    # Erweiterungsanschluss J3 (2x7, 90°): Display und I2C-Teile, siehe ERWEITERUNG_J3.md
    C["J3"] = {"1": "P3V3", "2": "GND", "3": "SCK_D", "4": "GND", "5": "MOSI_D", "6": "IO10", "7": "IO9", "8": "IO14",
               "9": "EN", "10": "GND", "11": "IO43", "12": "IO0", "13": "GND", "14": "IO3"}   # 11 SDA, 12 SCL, 14 Touch-INT
    # DevKit
    C["XL"] = {str(i + 1): n for i, n in enumerate(DK_LEFT) if n}
    C["XR"] = {str(i + 1): n for i, n in enumerate(DK_RIGHT) if n}
    # Versorgung
    # 1-Wire DS18B20 (Vorlauf/Rücklauf): J4/J5 parallel, 4k7 Pull-up, 100 Ω Schutz zum GPIO
    # Review 7.12.: 3V3 zum Fühler über 47 Ω (Kurzschluss im Kabel setzt den ESP nicht zurück) + 100n am Stecker,
    # DQ mit Klemmdioden nach 3V3/GND (ESD/Burst auf dem Fühlerkabel)
    for j in ("J4", "J5"):
        C[j] = {"1": "P3V3S", "2": "OW", "3": "GND"}
    C["R76"] = {"1": "P3V3", "2": "P3V3S"}                      # 47
    C["C13"] = {"1": "P3V3S", "2": "GND"}                       # 100n
    C["D37"] = {"1": "P3V3", "2": "OW"}                         # BAT43: OW -> 3V3
    C["D38"] = {"1": "OW", "2": "GND"}                          # BAT43: GND -> OW
    C["R46"] = {"1": "OW", "2": "P3V3"}                         # 4k7
    C["R47"] = {"1": "IO20", "2": "OW"}                         # 100
    # Review 7.12.: Rücklesen der 595-Kette (QH' von U5) an IO19: Firmware prüft, ob die Bits ankommen
    C["R78"] = {"1": "SERBACK", "2": "IO19"}                    # 1k
    # Rücklesen A zur CPU (J1-10, CPU-Seite von K5): kommen die eigenen Antworten an? Sonst JP1 gezogen oder K5 hängt
    # -> Firmware geht in den Bypass. IO48 = RGB-LED des Klons (flackert dann, harmlos).
    C["R79"] = {"1": "CBUS_A", "2": "IO48"}                     # 100k
    C["R80"] = {"1": "IO48", "2": "GND"}                        # 200k
    C["X1"] = {"2": "L", "1": "N"}                            # gedreht: Pad 2 links = L, Pad 1 rechts = N
    C["F1"] = {"1": "LF", "2": "L"}
    C["RV1"] = {"1": "LF", "2": "N"}
    C["PS1"] = {"1": "LF", "3": "N", "5": "ACNC", "16": "P5V", "14": "GND"}
    C["C1"] = {"1": "P5V", "2": "GND"}                          # 470u
    C["C2"] = {"1": "P3V3", "2": "GND"}                         # 10u
    for c in ("C3", "C4", "C5", "C6"):                          # 100n an den 595
        C[c] = {"1": "P3V3", "2": "GND"}
    C["C7"] = {"1": "P5V", "2": "GND"}                          # 100n Netzteil
    C["C8"] = {"1": "P3V3", "2": "GND"}                         # 100n DevKit 3V3
    C["C9"] = {"1": "P5V", "2": "GND"}                          # 100n Relais
    C["C10"] = {"1": "P3V3", "2": "GND"}                        # 100n J3
    if PCBA:
        # MMBT3904 (SOT-23): 1 B, 2 E, 3 C statt BC547 (TO-92): 1 C, 2 B, 3 E
        for q in ("Q2", "Q3"):
            c_, b_, e_ = C[q]["1"], C[q]["2"], C[q]["3"]
            C[q] = {"1": b_, "2": e_, "3": c_}
        # IRM-03-5 (THT, auch PCBA): NC-Pin 5 (neben N) wie Primärseite behandeln (Netz der Klasse AC)
        C["PS1"]["5"] = "ACNC5"
    # MOSI/SCK: DevKit-Namen
    for ref in C:
        for p, n in C[ref].items():
            if n == "IO11": C[ref][p] = "MOSI"
            if n == "IO12": C[ref][p] = "SCK"
            if n == "IO45": C[ref][p] = "RCLK"
    return C


VALUES = {}


def values():
    v = {"J1": "CPU (Kabel vom CPU-Board)", "J2": "X4 Platine", "J3": "Erweiterung", "XL": "DevKit L", "XR": "DevKit R",
         "X1": "230V~", "F1": "T500mA", "RV1": "S07K275", "PS1": "IRM-03-5",
         "C1": "470u", "C2": "10u", "D1": "LL4148", "D3": "BAT43", "Q1": "AO3400A", "Q2": "BC547",
         "Q3": "BC547", "Q4": "AO3400A", "R1": "100", "R2": "100k", "R3": "1k", "R4": "100k", "R5": "1k", "R6": "100k",
         "R7": "4k7", "R8": "4k7", "R9": "100k", "R42": "100k", "R43": "470k", "R44": "47", "R45": "47",
         "U6": "74HC123", "C11": "2u2", "JP1": "Bypass", "D36": "BAT43", "D37": "BAT43", "D38": "BAT43",
         "R76": "47", "R77": "100k", "R78": "1k", "C13": "100n", "R79": "100k", "R80": "200k",
         "J4": "DS18B20 1", "J5": "DS18B20 2", "R46": "4k7", "R47": "100"}
    for c in ("C3", "C4", "C5", "C6", "C7", "C8", "C9", "C10", "C12"):
        v[c] = "100n"
    for k in ("K1", "K2", "K3", "K4", "K5"):
        v[k] = "IM03TS"
    for u in ("U2", "U3", "U4", "U5"):
        v[u] = "74HC595"
    for i in range(1, 8):
        v[f"OK{i}"] = "LTV847"
    for i in range(len(DIVIDERS)):
        v[f"R{R_DIV + 2 * i}"] = "100k"
        v[f"R{R_DIV + 1 + 2 * i}"] = "200k"
    for i in range(R_OK, R_OK + 26):
        v[f"R{i}"] = "1k"      # Review 7.12.: IF ≈ 2 mA statt 0,95 mA (CTR-Reserve auch bei Minimal-Exemplar + Alterung)
    for i in range(10, 36):
        v[f"D{i}"] = "LL4148"
    if PCBA:   # Bestückungsvariante (alles SMD außer Steckverbindern)
        v = {k: {"LL4148": "1N4148W", "BAT43": "BAT54GW", "IM03TS": "G6K-2F-Y", "LTV847": "LTV-847S",
                 "BC547": "MMBT3904", "S07K275": "CU4032K275G2"}.get(x, x)
             for k, x in v.items()}
    return v


FP = {
    "R": ("Resistor_SMD", "R_1206_3216Metric_Pad1.30x1.75mm_HandSolder"),
    "D": ("Diode_SMD", "D_1206_3216Metric_Pad1.42x1.75mm_HandSolder"),   # MiniMELF (LL4148, BAT43) auf 1206-Pads
    "DIP": ("Package_DIP", "DIP-16_W7.62mm_Socket"),
    "K": ("Relay_THT", "Relay_DPDT_AXICOM_IMSeries_Pitch5.08mm"),
    "OPTO": ("Package_DIP", "DIP-16_W7.62mm_Socket"),
    "LOGIC": ("Package_DIP", "DIP-16_W7.62mm_Socket"),
    "IDC26": ("Connector_IDC", "IDC-Header_2x13_P2.54mm_Horizontal"),
    "IDC14W": ("Connector_IDC", "IDC-Header_2x07_P2.54mm_Horizontal"),
    "SOCK22": ("Connector_PinSocket_2.54mm", "PinSocket_1x22_P2.54mm_Vertical"),
    "IRM": ("Converter_ACDC", "Converter_ACDC_MeanWell_IRM-03-xx_THT"),
    # steckbar, stehend (nichts über die Kanten, mehr Sicherheit): Grundleiste MSTBVA 2,5/2-G-5,08
    # + Stecker MVSTBR 2,5/2-ST-5,08 (Leiter 90° zur Steckrichtung, also flach nach hinten)
    "TB": ("Connector_Phoenix_MSTB", "PhoenixContact_MSTBVA_2,5_2-G-5,08_1x02_P5.08mm_Vertical"),
    # 1-Wire: Grundleiste MCV 1,5/3-G-3,5 stehend + Stecker FMC 1,5/3-ST-3,5 (Push-in)
    "TB3": ("Connector_Phoenix_MC", "PhoenixContact_MCV_1,5_3-G-3.5_1x03_P3.50mm_Vertical"),
    "FUSE": ("Fuse", "Fuseholder_TR5_Littelfuse_No560_No460"),
    "VAR": ("Varistor", "RV_Disc_D7mm_W4.2mm_P5mm"),
    "CP10": ("Capacitor_THT", "CP_Radial_D10.0mm_P5.00mm"),
    "CP5": ("Capacitor_THT", "CP_Radial_D5.0mm_P2.00mm"),
    "C": ("Capacitor_THT", "C_Disc_D5.0mm_W2.5mm_P5.00mm"),
    "TO92": ("Package_TO_SOT_THT", "TO-92_Inline"),
    "C1206": ("Capacitor_SMD", "C_1206_3216Metric_Pad1.33x1.80mm_HandSolder"),   # Keramik X7R 10u (C2) / 2u2 (C11)
    "JP": ("Connector_PinHeader_2.54mm", "PinHeader_1x02_P2.54mm_Vertical"),
    "SOT23": ("Package_TO_SOT_SMD", "SOT-23"),
    "JP3": ("Jumper", "SolderJumper-3_P1.3mm_Bridged12_RoundedPad1.0x1.5mm"),
    "HOLE": ("MountingHole", "MountingHole_3.2mm_M3"),
}
HAND_FP = dict(FP)
if PCBA:   # Bestückungsvariante: alle Bauteile SMD, nur Steckverbinder (J1-J3, X1, DevKit-Buchsen, JP1) THT
    FP["R"] = ("Resistor_SMD", "R_0805_2012Metric")
    FP["D"] = ("Diode_SMD", "D_SOD-123")
    FP["C"] = ("Capacitor_SMD", "C_0805_2012Metric")
    FP["C1206"] = ("Capacitor_SMD", "C_1206_3216Metric")              # 10u / 2u2 X7R nur als 1206 (Basic C50254)
    # 470u: Panasonic EEHZK1E471P Hybrid-Polymer 10 x 10,2, 125 °C / 4000 h (Langlebigkeit im warmen Gehäuse)
    FP["CP10"] = ("Capacitor_SMD", "CP_Elec_10x10.5")
    FP["K"] = ("Relay_SMD", "Relay_DPDT_Omron_G6K-2F-Y")               # Belegung wie Axicom IM (Datenblatt geprüft)
    FP["OPTO"] = ("Package_DIP", "SMDIP-16_W9.53mm")                   # LTV-847S
    FP["LOGIC"] = ("Package_SO", "SOIC-16_3.9x9.9mm_P1.27mm")          # 74HC595D, 74HC123D
    FP["TO92"] = ("Package_TO_SOT_SMD", "SOT-23")                      # MMBT3904
    # IRM-03-5S (SMD) wird nicht verwendet: auch hier IRM-03-5 THT, von Hand gelötet
    FP["FUSE"] = ("Fuse", "Fuse_Littelfuse-NANO2-451_453")             # 2410 (6,1 x 2,5), JFC2410-0500TS
    FP["VAR"] = None                                                   # 4032 (10,2 x 8), eigener Footprint
PCBA_SHIFT = {}            # ref -> (dx, dy) nach der Platzierung (nur PCBA)

# Primärbereich: Schlitz (geschlossene Innenkontur, 2 mm breit) zwischen 230-V-Seite und Rest
# 230-V-Block hinten links (X1 an der Hinterkante). Schlitz: rechts neben X1/F1/RV1 (x 26-28), darunter (y 37-39) und
# unter dem Modul zwischen NC-Pin (x 7,8) und Ausgang (x 25,6)
SLOT = [(27, 16.5), (29, 16.5), (29, 39), (18, 39), (18, 63), (16, 63), (16, 37), (27, 37)]
# Grundfläche des Netzteilmoduls (Gehäuse) – darunter keine Leiterbahnen/Flächen außer der 230-V-Reihe oben
PS_PIN1 = (8.8, 28.8)     # IRM längs: AC-Pins 1/3 hinten links, NC-Pin 5 vorne links, Ausgang 14/16 vorne rechts
# Stecker an der Hinterkante (Pin 1 jeweils links, ungerade Pins vorne)
J3X, J2X, J1X, JY = 32.9, 59.5, 101.6, 14.0  # rechts vom 230-V-Block: J3, J2, J1 gewinkelt, Steckseite zur Hinterkante
# J1 (CPU) rechts: liegt im Einschub über dem X4-Stecker des CPU-Boards; genaue x-Lage noch messen
# Optokoppler-Raster (Zeilen 1-3): 595 | R | OK A | D | R | OK B | D
X595, XRA, XOKA, XDA, XRB, XOKB, XDB = (x + 0.6 for x in (42.6, 54.6, 59.0, 71.0, 76.3, 80.7, 92.7))   # +0,6: Platz für J5
Y0, DY = (27.8 if PCBA else 26.3), 24.6     # PCBA: Platz für die tieferen SMD-Relais
Y4 = 67.4                  # Zeile 4 (U5 + OK7) links vorne, vor dem Netzteil (≥ 6 mm zum NC-Pin, davor J4/J5)
DXD = 0.5 if PCBA else 0.0  # PCBA: Dioden etwas weiter weg von den breiteren SMDIP-Optokopplern


def var4032(board):
    """SMD-Varistor 4032 (TDK CU4032K275G2, 10,2 x 8,0 x 4,5 mm, Anschlusslänge AL 1,5).
    Pads nach TDK-Datenblatt („Recommended solder pad layout“, B72660M0271K093): A = 3,5 (Höhe), B = 2,8 (Länge),
    C = 6,5 (Abstand) -> Mitte ±4,65. Das dort genannte D = 10,1 passt nicht zu B + C + B = 12,1 (Wert der Bauform 3225,
    C = 4,5); mit D = 10,1 endete das Pad vor dem Bauteilende, also C = 6,5 maßgeblich."""
    m = pcbnew.FOOTPRINT(board)
    m.SetFPID(pcbnew.LIB_ID("x4board", "VAR_4032_SMD"))
    m.SetAttributes(pcbnew.FP_SMD)   # sonst fehlt RV1 im SMD-Positionsexport (BOM/Positionsdatei)
    for num, x in (("1", -4.65), ("2", 4.65)):
        p = pcbnew.PAD(m); p.SetNumber(num); p.SetShape(pcbnew.PAD_SHAPE_RECT)
        p.SetAttribute(pcbnew.PAD_ATTRIB_SMD); p.SetLayerSet(p.SMDMask())
        p.SetSize(P(2.8, 3.5)); p.SetPosition(P(x, 0)); m.Add(p)
    for layer, (hx, hy), w in ((pcbnew.F_CrtYd, (6.3, 4.25), 0.05), (pcbnew.F_Fab, (5.1, 4.0), 0.1)):
        for a_, b_ in [((-hx, -hy), (hx, -hy)), ((hx, -hy), (hx, hy)), ((hx, hy), (-hx, hy)), ((-hx, hy), (-hx, -hy))]:
            g = pcbnew.PCB_SHAPE(m); g.SetShape(pcbnew.SHAPE_T_SEGMENT); g.SetLayer(layer)
            g.SetStart(P(*a_)); g.SetEnd(P(*b_)); g.SetWidth(mm(w)); m.Add(g)
    return m


def pad_center(m):
    xs = [pcbnew.ToMM(p.GetPosition().x) for p in m.Pads()]
    ys = [pcbnew.ToMM(p.GetPosition().y) for p in m.Pads()]
    return (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2


def place():
    C = build_netlist()
    V = values()
    board = pcbnew.NewBoard(PLACE)
    ds = board.GetDesignSettings()
    ds.SetCopperLayerCount(2)
    nc = ds.m_NetSettings.GetDefaultNetclass()
    nc.SetClearance(mm(0.2)); nc.SetTrackWidth(mm(0.3)); nc.SetViaDiameter(mm(0.7)); nc.SetViaDrill(mm(0.35))
    ds.m_TrackMinWidth = mm(0.2); ds.m_MinClearance = mm(0.2); ds.m_CopperEdgeClearance = mm(0.3)
    ds.m_ViasMinSize = mm(0.6); ds.m_MinThroughDrill = mm(0.3)
    pwr = pcbnew.NETCLASS("Power")
    pwr.SetClearance(mm(0.25)); pwr.SetTrackWidth(mm(0.6)); pwr.SetViaDiameter(mm(0.9)); pwr.SetViaDrill(mm(0.45))
    ds.m_NetSettings.SetNetclass("Power", pwr)
    ac = pcbnew.NETCLASS("AC")
    ac.SetClearance(mm(2.0)); ac.SetTrackWidth(mm(1.0)); ac.SetViaDiameter(mm(1.6)); ac.SetViaDrill(mm(0.8))
    ds.m_NetSettings.SetNetclass("AC", ac)

    NETS = {}
    allnets = sorted({n for pads in C.values() for n in pads.values()})
    for n in allnets:
        ni = pcbnew.NETINFO_ITEM(board, n); board.Add(ni); NETS[n] = ni
    for n in POWER_NETS:
        ds.m_NetSettings.SetNetclassPatternAssignment(n, "Power")
    for n in AC_NETS:
        if n in NETS:
            ds.m_NetSettings.SetNetclassPatternAssignment(n, "AC")

    placed = {}

    def load(spec):
        if spec is None:
            return var4032(board)
        m = pcbnew.FootprintLoad(LIB + spec[0] + ".pretty", spec[1])
        if m is None:
            sys.exit(f"Footprint fehlt: {spec}")
        return m

    def fp(kind, ref, x, y, rot=0, back=False, center=None):
        """Handlöt-Koordinaten (Ursprung des THT-Footprints). PCBA mit anderem Footprint: gleiche Pad-Mitte
        wie der Handlöt-Footprint (bzw. center=(x, y) direkt), dazu PCBA_SHIFT[ref]."""
        m = load(FP[kind])
        m.SetReference(ref); m.SetValue(V.get(ref, ""))
        m.SetPosition(P(x, y)); m.SetOrientationDegrees(rot)
        if PCBA and (FP[kind] != HAND_FP[kind] or center):
            if center:
                cx, cy = center
            else:
                h = load(HAND_FP[kind]); h.SetPosition(P(x, y)); h.SetOrientationDegrees(rot)
                cx, cy = pad_center(h)
            px, py = pad_center(m)
            dx, dy = PCBA_SHIFT.get(ref, (0, 0))
            m.SetPosition(P(x + cx - px + dx, y + cy - py + dy))
        m.Reference().SetVisible(False); m.Value().SetVisible(False)
        board.Add(m)
        if back:
            m.Flip(m.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
        pads = C.get(ref, {})
        for p in m.Pads():
            n = pads.get(p.GetNumber())
            if n:
                p.SetNet(NETS[n])
        placed[ref] = m
        return m

    # ================= Versorgung 230 V -> 5 V (hinten links) =================
    # X1 steckbar an der Hinterkante (Stecker von hinten), davor F1 und RV1, dahinter das Netzteil längs
    fp("TB", "X1", 14.5, 6.0, rot=180)            # stehend nahe der Hinterkante; Pad 1 (x 14,5) = N, Pad 2 (x 9,42) = L
    if not PCBA:
        fp("FUSE", "F1", 10.4, 22.5, rot=90)      # 1 (10,4 / 22,5) = LF, 2 (10,4 / 17,42) = L
        fp("VAR", "RV1", 22.0, 23.5, rot=90)      # 1 = LF (22 / 23,5), 2 = N (23,8 / 18,5)
        fp("IRM", "PS1", *PS_PIN1, rot=0)
        fp("C", "C7", 33.0, 59.3, rot=90)         # 100n am Netzteilausgang
    else:
        # SMD-Block: F1 senkrecht unter L, RV1 quer (N links, LF rechts), IRM-03-5S darunter (AC-Pins links)
        fp("FUSE", "F1", 9.42, 18.0, rot=90, center=(9.42, 18.0))
        fp("VAR", "RV1", 19.6, 18.0, rot=180, center=(19.6, 18.0))   # x 19,6: GND-Fläche ab 31,8 >= 6 mm   # Pad 1 rechts = LF, Pad 2 links = N
        fp("IRM", "PS1", *PS_PIN1, rot=0)         # THT wie Handvariante
        fp("C", "C7", 39.0, 57.7, rot=270, center=(39.0, 57.7))   # oben P5V, unten GND (kreuzungsfrei zu PS1)

    # ================= Stecker an der Hinterkante: J3, J1, J2 rechts vom 230-V-Block; Relais davor =================
    fp("IDC14W", "J3", J3X, JY, rot=90)
    fp("IDC26", "J1", J1X, JY, rot=90)
    fp("IDC26", "J2", J2X, JY, rot=90)
    fp("C", "C10", 36.0, 18.5, rot=0)
    for i, (ref, a, b) in enumerate(RELAYS):
        if PCBA:
            PCBA_SHIFT[ref] = (0, 1.3)            # SMD-Pads (Reihen 7 mm) weg von J1/J2
        fp("K", ref, 61.0 + 11.0 * i, 22.0, rot=90)
    # Relaistreiber rechts neben der Relaisreihe: Q1 (PWM) und Q4 (Watchdog) in Reihe
    fp("SOT23", "Q1", 116.0, 18.5, rot=0)
    fp("SOT23", "Q4", 120.5, 18.5, rot=0)
    fp("D", "D1", 125.5, 18.5, rot=0)
    fp("R", "R1", 117.2, 22.7)
    fp("R", "R2", 122.4, 22.7)
    fp("R", "R42", 127.6, 22.7)
    fp("C", "C9", 129.5, 18.5, rot=0)
    fp("JP", "JP1", 100.0, 30.0, rot=90)          # Bypass-Jumper (Spulenstrom) vor K5
    # Watchdog U6 (74HC123) zwischen Optokoppler-Block und DevKit
    fp("LOGIC", "U6", 99.5, 58.5)
    fp("C", "C12", 106.0, 54.6, rot=180)         # 100n direkt an Pin 16 (3V3), Pad 1 rechts
    fp("R", "R43", 101.0, 79.8)
    fp("C1206", "C11", 106.0, 79.8)
    fp("D", "D36", 101.0, 82.8, rot=180)         # Schottky parallel zu R43
    # Serienwiderstände SCK/MOSI zum Display (J3)
    if PCBA:   # Netzteil reicht bis x 36,4: oberhalb neben C10
        fp("R", "R44", 42.2, 18.5, center=(42.2, 18.5))
        fp("R", "R45", 45.8, 18.5, center=(45.8, 18.5))
    else:
        fp("R", "R44", 36.5, 24.5)
        fp("R", "R45", 36.5, 27.5)

    # ================= DevKit rechts vorne, Antenne über die Vorderkante, USB nach hinten =================
    # Um 180° gedreht: J1-Reihe des DevKit (3V3, RST, 4 …) rechts (XL), J3-Reihe (G, TX, RX …) links (XR)
    fp("SOCK22", "XL", DK_XL, DK_Y1, rot=180)
    fp("SOCK22", "XR", DK_XR, DK_Y1, rot=180)

    # ================= Raster: je Zeile 595 + 2 Optokoppler (Zeilen 1-3), Zeile 4 links unter dem Netzteil =================
    def ok_group(u, oks, x595, y, rn, dn, xs):
        fp("LOGIC", u, x595, y)
        for j, (ok, row, side, chans) in enumerate(oks):
            xr, xo, xd = xs[j]
            xd += DXD
            fp("OPTO", ok, xo, y)
            for k, q, bit in chans:
                ya = y + 5.08 * (k - 1)                 # Anode Kanal k (Pin 2k-1)
                fp("R", f"R{rn}", xr, ya)                # 1 links (595), 2 rechts (Anode)
                ye = y + 2.54 + 5.08 * (k - 1)          # Emitter Kanal k (Pin 17-2k)
                fp("D", f"D{dn}", xd, ye, rot=180)      # 2 (Anode) links am Emitter, 1 (Kathode) rechts
                rn += 1; dn += 1
        return rn, dn
    rn, dn = R_OK, 10
    for r, (u, oks) in enumerate(OK_ROWS):
        if r < 3:
            y = Y0 + DY * r
            rn, dn = ok_group(u, oks, X595, y, rn, dn, [(XRA, XOKA, XDA), (XRB, XOKB, XDB)])
            fp("C", f"C{3 + r}", X595 + 1.3, y - 3.4, rot=0)   # 100n über dem 595
        else:
            rn, dn = ok_group(u, oks, 7.0, Y4, rn, dn, [(19.0, 23.4, 35.4)])
            fp("C", "C6", 19.0, Y4 + 12.0, rot=270)         # zwischen U5 und OK7 (vorne J4/J5)

    # ================= Teiler 100k/200k unter dem DevKit, zwischen den Buchsenleisten =================
    # PCBA: Zeilen in der Reihenfolge der zugehörigen DevKit-Pins (weniger Kreuzungen unter dem DevKit)
    def pin_y(gpio):
        row = DK_LEFT if gpio in DK_LEFT else DK_RIGHT
        return DK_Y1 - 2.54 * row.index(gpio)
    order = list(range(len(DIVIDERS)))
    order.sort(key=lambda i: pin_y(DIVIDERS[i][1]))   # beide Varianten (v2.2: Handvariante sonst IO8 offen)
    for r, i in enumerate(order):
        fp("R", f"R{R_DIV + 2 * i}", DK_XR + 6.0, 47.0 + 3.0 * r)
        fp("R", f"R{R_DIV + 1 + 2 * i}", DK_XL - 6.0, 47.0 + 3.0 * r)

    # ================= Bus-Brücke hinter dem DevKit (nur flache Teile im USB-Steckweg) =================
    fp("R", "R9", 134.5, 22.7)
    for col, refs in ((117.0, ("Q2", "R3", "R4", "R7")), (128.0, ("Q3", "R5", "R6", "D3", "R8"))):
        y = 27.3
        for ref in refs:
            if ref.startswith("Q"):
                fp("TO92", ref, col - 1.27, y); y += 4.6
            elif ref.startswith("D"):
                fp("D", ref, col, y, rot=180); y += 2.9
            else:
                fp("R", ref, col, y); y += 2.9
    # ================= 1-Wire DS18B20: J4/J5 an der Vorderkante (gegenüber J1-J3), Steckseite bündig vorne =================
    J4X = RAIL + 4.1                                   # MCV stehend: Courtyard x -2,95 … +9,95, y -4,75 … +3,5 um Pin 1
    fp("TB3", "J4", J4X, H - 5.0, rot=0)
    fp("TB3", "J5", J4X + 18.3, H - 5.0, rot=0)
    fp("R", "R46", 36.5, Y4 + 14.0)                    # 4k7 Pull-up
    fp("R", "R47", 36.5, Y4 + 17.0)                    # 100 Ω zu IO20
    fp("R", "R76", 36.5, Y4 + 20.5)                    # 47 Ω in 3V3 zu den Fühlern
    fp("D", "D37", 40.3, Y4 + 14.6, rot=90)            # Klemmdioden DQ
    fp("D", "D38", 40.3, Y4 + 19.8, rot=90)
    fp("C", "C13", J4X + 12.6, H - 3.6, rot=90)        # 100n zwischen J4 und J5
    fp("R", "R77", 122.5, 40.6)                        # 100k PU10 -> PBUS_B (neben R8)
    fp("R", "R78", 123.0, 44.6)                        # 1k QH' U5 -> IO19 (unter dem DevKit)
    fp("R", "R79", 122.5, 34.4)                        # Teiler J1-10 -> IO48: bei der Bus-Brücke, nahe J1
    fp("R", "R80", 122.5, 37.4)                        # (unter dem DevKit blockierten sie den Leitungskanal)
    if PCBA:   # 10 x 10,2 SMD hochkant: zwischen D17 und DevKit-Buchsenleiste nur ≈ 12,7 mm Platz
        fp("CP10", "C1", 102.5, 46.6, rot=270, center=(102.6, 46.6))   # Pad 1 (+) oben zur 5-V-Leitung
    else:
        fp("CP10", "C1", 100.0, 47.0, rot=0)      # Puffer WLAN-Spitzen neben dem DevKit (5V-Pin über Leitung unter dem DevKit)
    fp("C1206", "C2", 102.5, 95.0, rot=0)         # 3V3: 10u X7R Keramik statt Elko (Langlebigkeit)
    fp("C", "C8", 99.5, 88.5, rot=0)

    # ================= Vorverlegung 230 V (1 mm, nicht vom Router) =================
    def track(pts, net, layer=pcbnew.F_Cu, w=1.0):
        for a_, b_ in zip(pts, pts[1:]):
            t = pcbnew.PCB_TRACK(board); t.SetStart(P(*a_)); t.SetEnd(P(*b_))
            t.SetWidth(mm(w)); t.SetLayer(layer); t.SetNet(NETS[net]); t.SetLocked(True); board.Add(t)

    def padpos(ref, num):
        p = [p for p in placed[ref].Pads() if p.GetNumber() == num][0]
        return round(pcbnew.ToMM(p.GetPosition().x), 3), round(pcbnew.ToMM(p.GetPosition().y), 3)

    x1l, x1n = padpos("X1", "2"), padpos("X1", "1")
    psl, psn = padpos("PS1", "1"), padpos("PS1", "3")
    if not PCBA:
        f1lf, f1l = padpos("F1", "1"), padpos("F1", "2")
        rvlf, rvn = padpos("RV1", "1"), padpos("RV1", "2")
        track([x1l, f1l], "L")
        track([f1lf, psl], "LF")
        track([f1lf, (f1lf[0] + 1.0, rvlf[1]), rvlf], "LF")
        track([x1n, (16.5, x1n[1] + 2.0), (16.5, psn[1]), psn], "N", layer=pcbnew.B_Cu)
        track([(16.5, rvn[1]), rvn], "N", layer=pcbnew.B_Cu)
    else:
        fa, fb = padpos("F1", "1"), padpos("F1", "2")
        f1l, f1lf = (fa, fb) if fa[1] < fb[1] else (fb, fa)     # oberes Pad = L, unteres = LF
        for p in placed["F1"].Pads():
            p.SetNet(NETS["L" if (round(pcbnew.ToMM(p.GetPosition().y), 3) == f1l[1]) else "LF"])
        rvlf, rvn = padpos("RV1", "1"), padpos("RV1", "2")
        YLF = 25.0
        track([x1l, f1l], "L")
        track([f1lf, (f1lf[0], YLF), (rvlf[0], YLF), rvlf], "LF")
        track([(f1lf[0], YLF), (psl[0], YLF + (f1lf[0] - psl[0])), psl], "LF")
        track([x1n, (rvn[0], x1n[1] + 2.4), rvn], "N")
        vx = 12.0
        track([x1n, (x1n[0], psn[1] - 2.5), (vx, psn[1])], "N", layer=pcbnew.B_Cu)
        v = pcbnew.PCB_VIA(board); v.SetPosition(P(vx, psn[1])); v.SetWidth(mm(1.6)); v.SetDrill(mm(0.8))
        v.SetNet(NETS["N"]); v.SetLocked(True); board.Add(v)
        track([(vx, psn[1]), psn], "N")
        # Ausgang IRM-03-5 (THT) fest zu C7: Freerouting fand den Weg aus dem Sperrbereich nicht
        p16, p14 = padpos("PS1", "16"), padpos("PS1", "14")
        c7a, c7b = sorted((padpos("C7", "1"), padpos("C7", "2")), key=lambda q: q[1])   # oben, unten
        track([p16, (c7a[0] - 2.55, p16[1]), c7a], "P5V", w=0.8)
        track([p14, (c7b[0] - 0.63, p14[1]), c7b], "GND", w=0.8)
        # SCK vom DevKit (XL 18) fest auf B.Cu zwischen den XR-Pins 17/18 hindurch bis vor die Optokoppler (Via x 64):
        # Freerouting ließ diese Strecke zweimal offen -> per Hand gelegt
        sck = padpos("XL", "18"); ys = sck[1] + 1.27
        track([sck, (sck[0] - 1.27, ys), (64.0, ys)], "SCK", layer=pcbnew.B_Cu, w=0.3)
        v = pcbnew.PCB_VIA(board); v.SetPosition(P(64.0, ys)); v.SetWidth(mm(0.7)); v.SetDrill(mm(0.35))
        v.SetNet(NETS["SCK"]); v.SetLocked(True); board.Add(v)

    if not PCBA:   # U5 Pin 16 (3V3) ist oben von der Sperrfläche, rechts von R74 eingeschlossen: fest zu C6 (+)
        u16, c6p = padpos("U5", "16"), padpos("C6", "1")
        xg = u16[0] + 1.48                       # Gasse zwischen U5-Pads und R74/R75
        track([u16, (xg, u16[1]), (xg, c6p[1]), c6p], "P3V3", w=0.5)

    # 5 V zum DevKit (rechte Reihe, Pin 21): fest hinter dem Ende der Buchsenleisten entlang zu C1 (+),
    # sonst findet Freerouting am rechten Rand keinen Platz mehr
    p5 = padpos("XL", "21"); c1p = padpos("C1", "1")
    yb = DK_Y1 - 21 * 2.54 - 1.65              # hinter Pin 22
    track([p5, (p5[0] - 2.4, p5[1]), (p5[0] - 2.4, yb), (c1p[0] + 3.0, yb), (c1p[0], yb + 3.0), c1p], "P5V", w=0.6)

    # GND-Pads der Stecker voll anbinden
    for f in board.GetFootprints():
        for p in f.Pads():
            if p.GetNetname() in ("GND", "P5V") and f.GetReference() in ("J1", "J2", "J3", "PS1", "XL", "XR"):
                p.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)
            # PCBA: dichter gepackt, Thermal-Stege der GND-Pads werden teils von Leiterbahnen verdrängt
            elif PCBA and p.GetNetname() == "GND" and p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH:
                p.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)

    # ================= Umriss, Schlitz =================
    def poly_edge(pts):
        for i in range(len(pts)):
            s = pcbnew.PCB_SHAPE(board); s.SetShape(pcbnew.SHAPE_T_SEGMENT)
            s.SetStart(P(*pts[i])); s.SetEnd(P(*pts[(i + 1) % len(pts)]))
            s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1)); board.Add(s)
    poly_edge([(0, 0), (W, 0), (W, H), (0, H)])
    if not PCBA:
        poly_edge(SLOT)
    else:   # Schlitz 2 mm zwischen RV1/F1 (230 V) und J3/C10: Kriechweg RV1 -> J3 von ≈ 6-8 mm auf > 15 mm
        poly_edge([(28.0, 9.0), (30.0, 9.0), (30.0, 26.0), (28.0, 26.0)])

    def keepout(pts, tracks=True, vias=True, pour=False, fps=False, name=""):
        z = pcbnew.ZONE(board)
        z.SetIsRuleArea(True)
        z.SetDoNotAllowCopperPour(pour); z.SetDoNotAllowTracks(tracks); z.SetDoNotAllowVias(vias)
        z.SetDoNotAllowPads(fps); z.SetDoNotAllowFootprints(fps)
        ls = pcbnew.LSET(); ls.AddLayer(pcbnew.F_Cu); ls.AddLayer(pcbnew.B_Cu); z.SetLayerSet(ls)
        if name: z.SetZoneName(name)
        ol = z.Outline(); ol.NewOutline()
        for x, y in pts: ol.Append(mm(x), mm(y))
        board.Add(z)
    K = 0.45
    keepout([(0, 0), (W, 0), (W, K), (0, K)])
    keepout([(0, H - K), (W, H - K), (W, H), (0, H)])
    # Einschubschienen links/rechts: weder Bauteile noch Kupfer
    keepout([(0, 0), (RAIL, 0), (RAIL, H), (0, H)], pour=True, fps=True, name="schiene_links")
    keepout([(W - RAIL, 0), (W, 0), (W, H), (W - RAIL, H)], pour=True, fps=True, name="schiene_rechts")
    if PCBA:
        # Primärbereich SMD: AC-Kupfer bis x 25,8 (RV1) bzw. 15 (N, linke Modulreihe bis y 61). Masseflächen und
        # Leiterbahnen >= 6 mm davon; unter dem Modul (rechte Hälfte) weder Leiterbahnen noch Flächen.
        keepout([(RAIL, 0), (31.8, 0), (31.8, 26.5), (33.6, 26.5), (33.6, 65.5), (17.5, 65.5), (17.5, 67.5),
                 (RAIL, 67.5)], tracks=False, vias=False, pour=True, name="primaer")
        keepout([(26.3, 0), (31.8, 0), (31.8, 32.0), (26.3, 32.0)], pour=True, name="neben_RV1")
        keepout([(17.5, 26.5), (33.6, 26.5), (33.6, 52.0), (17.5, 52.0)], pour=True, name="unter_IRM")   # Ausgang 14/16 bei y 54/59
        keepout([(RAIL, 37.0), (17.5, 37.0), (17.5, 67.5), (RAIL, 67.5)], pour=True, name="um_NC")
    else:
        # Primärbereich (hinten links + um den NC-Pin): keine Masseflächen, >= 6,5 mm um alles mit 230 V
        # (Füllung der Masseflächen und Freerouting halten die 6-mm-Regel nicht von selbst ein)
        keepout([(RAIL, 0), (32.0, 0), (32.0, 41.5), (18.0, 41.5), (18.0, 67.0), (RAIL, 67.0)],
            tracks=False, vias=False, pour=True, name="primaer")
        # Leiterbahnen ebenso fern halten
        keepout([(25.5, 0), (32.0, 0), (32.0, 11.5), (25.5, 11.5)], pour=True, name="neben_X1")
        keepout([(29.0, 11.0), (32.0, 11.0), (32.0, 41.5), (29.0, 41.5)], pour=True, name="neben_schlitz")
        keepout([(RAIL, 39.5), (16.0, 39.5), (16.0, 66.5), (RAIL, 66.5)], pour=True, name="um_NC")   # NC-Pin-Rand 60,4 + 6,1
        # Rand um den Schlitz: keine Leiterbahnen/Vias (Freerouting kennt den Abstand zur Innenkontur nicht)
        keepout([(26.5, 16.0), (29.5, 16.0), (29.5, 39.5), (26.5, 39.5)], name="schlitz_r")
        keepout([(15.5, 36.5), (29.5, 36.5), (29.5, 39.5), (15.5, 39.5)], name="schlitz_h")
        keepout([(15.5, 36.5), (18.5, 36.5), (18.5, 63.5), (15.5, 63.5)], name="schlitz_l")
        # unter dem Netzteilmodul zwischen Schlitz und Ausgangspins: nichts
        keepout([(18.5, 39.5), (30.0, 39.5), (30.0, 52.0), (18.5, 52.0)], pour=True, name="unter_IRM")

    # ================= Beschriftung =================
    def text(s, x, y, size=1.0, layer=pcbnew.F_SilkS, just=0, rot=0, bold=False):
        t = pcbnew.PCB_TEXT(board)
        t.SetText(s); t.SetPosition(P(x, y)); t.SetLayer(layer)
        t.SetTextSize(P(size, size)); t.SetTextThickness(mm(size * (0.2 if bold else 0.15)))
        if rot: t.SetTextAngleDegrees(rot)
        if just < 0: t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT)
        if just > 0: t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_RIGHT)
        if layer == pcbnew.B_SilkS: t.SetMirrored(True)
        board.Add(t)
        return t

    def silk_line(a_, b_, layer=pcbnew.F_SilkS, w=0.15):
        s = pcbnew.PCB_SHAPE(board); s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(P(*a_)); s.SetEnd(P(*b_)); s.SetLayer(layer); s.SetWidth(mm(w)); board.Add(s)

    def silk_rect(x0, y0, x1, y1, layer=pcbnew.F_SilkS, w=0.15):
        for a_, b_ in [((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))]:
            silk_line(a_, b_, layer, w)

    # Schienenbereiche markieren
    for x in (RAIL, W - RAIL):
        silk_line((x, 1.0), (x, H - 1.0))
    text(f"Einschub: {RAIL:.0f} mm frei", RAIL / 2, H / 2, 1.0, rot=90)
    text(f"Einschub: {RAIL:.0f} mm frei", W - RAIL / 2, H / 2, 1.0, rot=90)
    # 230 V
    if PCBA:
        text("! 230 V !", 23.0, 8.5, 0.8, bold=True)
        text("X1", 21.0, 4.0, 1.0, bold=True)
    else:
        text("! 230 V !", 22.2, 14.0, 0.8, bold=True)
        text("X1", 21.0, 6.0, 1.0, bold=True)
    text("! 230 V ! Netzspannung", 11.0, 45.0, 1.2, bold=True, layer=pcbnew.B_SilkS, rot=90)
    text("N", x1n[0], 14.0, 1.0, bold=True); text("L", x1l[0], 14.0, 1.0, bold=True)
    # DevKit-Umriss (gemessen 28 x 57,15 + Antenne ≈ 6; Antenne vorne über der Kante, USB hinten)
    dkc = (DK_XL + DK_XR) / 2
    dk_m = (DK_LEN - 21 * 2.54) / 2
    silk_rect(dkc - DK_W / 2, max(0.3, DK_Y1 - 21 * 2.54 - dk_m), dkc + DK_W / 2, min(H - 0.3, DK_Y1 + dk_m + DK_ANT))
    text("ESP32-S3 DevKit", dkc, 43.4, 1.2)
    text("USB hinten", dkc, 41.8, 1.0)
    text("Antenne vorne", dkc, 97.5, 1.0)
    for i in range(22):
        y = DK_Y1 - 2.54 * i
        text(DK_LEFT_NAMES[i], DK_XL - 1.6, y, 0.8, just=1)
        text(DK_RIGHT_NAMES[i], DK_XR + 1.6, y, 0.8, just=-1)
    # Stecker
    text("J1 <- CPU-Board", J1X + 15.2, 12.0, 0.9, bold=True, layer=pcbnew.B_SilkS)
    text("J3 Erweiterung", J3X + 7.6, 12.0, 0.9, bold=True, layer=pcbnew.B_SilkS)
    text("J2 -> X4 Platine", J2X + 15.2, 12.0, 0.9, bold=True, layer=pcbnew.B_SilkS)
    text("J1 CPU", J1X - 4.2, JY - 7.0, 1.0, bold=True, rot=90)
    text("J2 X4", J2X - 4.2, JY - 7.0, 1.0, bold=True, rot=90)
    text("J3 Erw.", J3X - 4.2, JY - 7.0, 0.8, bold=True, rot=90)
    text("Relais K1-K5: Ruhe = Bypass", 87.0, 24.2, 0.8)
    text(f"ESP32-S3 X4-Board {BOARD_VERSION}", 70.0, 96.5, 1.2, layer=pcbnew.B_SilkS, bold=True)
    text("Trimatik-MC/B, Schaltplan v5.3", 70.0, 98.5, 1.0, layer=pcbnew.B_SilkS)
    for r, (u, oks) in enumerate(OK_ROWS):
        y = Y0 + DY * r if r < 3 else Y4
        for j, (ok, row, side, chans) in enumerate(oks):
            x = (XOKA if j == 0 else XOKB) if r < 3 else 23.4
            if r < 3:
                text(f"X4-{row[1:]} x Sp.{side}", x + 3.81, y + 20.4, 0.7)
            else:   # vorne liegen J4/J5
                text(f"X4-{row[1:]} x Sp.{side}", 39.9, y + 5.0, 0.7, rot=90)
    for j, jx in (("J4", J4X), ("J5", J4X + 18.3)):
        text(f"{j} DS18B20 1-Wire", jx + 3.5, H - 7.0, 0.9, bold=True, layer=pcbnew.B_SilkS)
        text("1 3V3 · 2 DQ · 3 GND", jx + 3.5, H - 5.0, 0.8, layer=pcbnew.B_SilkS)

    label_values(board, placed)

    pcbnew.SaveBoard(PLACE, board)
    ok = pcbnew.ExportSpecctraDSN(board, DSN)
    print("platziert:", PLACE, "| DSN-Export:", ok, "| Bauteile:", len(placed))


def label_values(board, placed):
    """Bauteilkennung + Wert jedes Bauteils als Bestückungsdruck (auf dem Körper bzw. erste freie Stelle daneben)."""
    SKIP = {"XL", "XR", "J1", "J2", "J3", "X1", "J4", "J5"}
    # Bauteile ohne freien Platz daneben: feste Position (x, y, Drehung)
    FIXED_LABEL = {"F1": (10.4, 19.96, 90, True),
                   "C1": (96.4, 47.0, 90, False), "C2": (98.6, 95.0, 90, False),
                   "PS1": (23.0, 47.0, 90, False)}
    if PCBA:
        FIXED_LABEL = {}

    def box(b, g=0.0):
        return [pcbnew.ToMM(b.GetLeft()) - g, pcbnew.ToMM(b.GetTop()) - g,
                pcbnew.ToMM(b.GetRight()) + g, pcbnew.ToMM(b.GetBottom()) + g]

    def hit(a, b):
        return not (a[2] <= b[0] or b[2] <= a[0] or a[3] <= b[1] or b[3] <= a[1])

    def body(f):
        bs = [box(g.GetBoundingBox()) for g in f.GraphicalItems()
              if g.GetLayer() == pcbnew.F_Fab and g.GetClass() == "PCB_SHAPE"]
        if bs:
            return [min(b[0] for b in bs), min(b[1] for b in bs), max(b[2] for b in bs), max(b[3] for b in bs)]
        cy = f.GetCourtyard(pcbnew.F_CrtYd)
        return box(cy.BBox()) if cy.OutlineCount() else box(f.GetBoundingBox(False))
    obst = []
    frames = {}
    for f in board.GetFootprints():
        fb = body(f)
        for p in f.Pads():
            pb = box(p.GetBoundingBox())
            if p.IsOnLayer(pcbnew.F_Cu):
                obst.append(box(p.GetBoundingBox(), 0.25))
            fb = [min(fb[0], pb[0]), min(fb[1], pb[1]), max(fb[2], pb[2]), max(fb[3], pb[3])]
        if not f.IsFlipped():
            b = body(f)
            obst.append([b[0] - 0.1, b[1] - 0.1, b[2] + 0.1, b[3] + 0.1])
        frames[f.GetReference()] = fb
    for t in board.GetDrawings():
        if t.GetClass() == "PCB_TEXT" and t.GetLayer() == pcbnew.F_SilkS:
            obst.append(box(t.GetBoundingBox(), 0.2))
        if t.GetClass() == "PCB_SHAPE" and t.GetLayer() == pcbnew.Edge_Cuts:
            obst.append(box(t.GetBoundingBox(), 0.4))

    def dist(b, x, y):
        dx = max(b[0] - x, 0, x - b[2]); dy = max(b[1] - y, 0, y - b[3])
        return math.hypot(dx, dy)

    def unique(ref, tb):
        pts = [(tb[0], tb[1]), (tb[2], tb[1]), (tb[0], tb[3]), (tb[2], tb[3]), ((tb[0] + tb[2]) / 2, (tb[1] + tb[3]) / 2)]
        own = min(dist(frames[ref], x, y) for x, y in pts)
        for r, fb in frames.items():
            if r != ref and not r.startswith("H") and min(dist(fb, x, y) for x, y in pts) < own + 0.2:
                return False
        return True
    missing = []
    for f in sorted(board.GetFootprints(), key=lambda f: f.GetReference()):
        ref = f.GetReference()
        if ref in SKIP or ref.startswith("H") or f.IsFlipped():
            continue
        cb = body(f)
        # Widerstände/Dioden/Kondensatoren: Wert auf den Körper (Bauteile sind dicht gepackt)
        t = pcbnew.PCB_TEXT(board)
        t.SetText(f"{ref} {f.GetValue()}"); t.SetLayer(pcbnew.F_SilkS)
        t.SetTextSize(P(0.8, 0.8)); t.SetTextThickness(mm(0.13))
        board.Add(t)
        if ref in FIXED_LABEL:
            x, y, rot, two = FIXED_LABEL[ref]
            t.SetText(f"{ref}\n{f.GetValue()}" if two else f"{ref} {f.GetValue()}")
            sz = 0.6 if two else 0.8
            t.SetTextSize(P(sz, sz)); t.SetTextThickness(mm(0.1 if two else 0.13))
            t.SetPosition(P(x, y)); t.SetTextAngleDegrees(rot)
            continue
        if ref[0] in "RD" and ref[1:].isdigit():
            # SMD-Widerstände und stehende Dioden sind zu klein für Schrift auf dem Körper: daneben (unten Suche)
            t.SetTextSize(P(0.6, 0.6)); t.SetTextThickness(mm(0.1))
        elif ref[0] == "C" and ref[1:].isdigit():
            # Text mittig auf den Körper (Fab-Umriss), Siebdruck auf dem Lackkörper ist zulässig
            ang = f.GetOrientationDegrees() % 180
            t.SetPosition(P((cb[0] + cb[2]) / 2, (cb[1] + cb[3]) / 2))
            t.SetTextAngleDegrees(90 if abs(ang - 90) < 1 else 0)
            t.SetTextSize(P(0.7, 0.7)); t.SetTextThickness(mm(0.12))
            # Kondensatoren sind kurz: Kennung über dem Wert
            t.SetText(f"{ref}\n{f.GetValue()}")
            t.SetTextSize(P(0.6, 0.6)); t.SetTextThickness(mm(0.1))
            if (cb[3] - cb[1]) > 5 and (cb[2] - cb[0]) > 5:
                # runde Elkos: unterhalb der Pads auf den Körper
                t.SetTextAngleDegrees(0); t.SetPosition(P((cb[0] + cb[2]) / 2, cb[3] - (cb[3] - cb[1]) * 0.25))
            continue
        cx, cyy = (cb[0] + cb[2]) / 2, (cb[1] + cb[3]) / 2
        if ref.startswith(("U", "OK", "K", "PS")):
            t.SetText(f.GetValue())
            t.SetPosition(P(cx, cyy)); t.SetTextAngleDegrees(90 if (cb[3] - cb[1]) > (cb[2] - cb[0]) else 0)
            t.SetTextSize(P(1.0, 1.0)); t.SetTextThickness(mm(0.15))
            t2 = pcbnew.PCB_TEXT(board); t2.SetText(ref); t2.SetLayer(pcbnew.F_SilkS)
            t2.SetTextSize(P(1.0, 1.0)); t2.SetTextThickness(mm(0.15))
            t2.SetTextAngleDegrees(t.GetTextAngleDegrees())
            off = 1.6
            if t.GetTextAngleDegrees() == 90:
                t2.SetPosition(P(cx + off, cyy))
            else:
                t2.SetPosition(P(cx, cyy + off))
            board.Add(t2)
            continue
        placed_ok = False
        for d in (0.35, 0.8, 1.4, 2.2, 3.0):
            if placed_ok:
                break
            for multi in (False, True):
                if placed_ok:
                    break
                t.SetText(f"{ref}\n{f.GetValue()}" if multi else f"{ref} {f.GetValue()}")
                cands = [(cb[2] + d, cyy, -1, 0), (cb[0] - d, cyy, 1, 0), (cx, cb[1] - d - 0.3, 0, 0),
                         (cx, cb[3] + d + 0.3, 0, 0)]
                for x, y, j, rot in cands:
                    t.SetTextAngleDegrees(rot)
                    t.SetHorizJustify({-1: pcbnew.GR_TEXT_H_ALIGN_LEFT, 0: pcbnew.GR_TEXT_H_ALIGN_CENTER,
                                       1: pcbnew.GR_TEXT_H_ALIGN_RIGHT}[j])
                    t.SetPosition(P(x, y))
                    tb = box(t.GetBoundingBox())
                    if tb[0] < 0.5 or tb[1] < 0.5 or tb[2] > W - 0.5 or tb[3] > H - 0.5:
                        continue
                    if any(hit(tb, o) for o in obst) or not unique(ref, tb):
                        continue
                    obst.append(box(t.GetBoundingBox(), 0.2)); placed_ok = True
                    break
        if not placed_ok:
            # kein freier Platz daneben: zweizeilig auf den Körper
            t.SetText(f"{ref}\n{f.GetValue()}"); t.SetTextAngleDegrees(0)
            t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_CENTER)
            sz = 0.45 if ref[0] in "RD" else 0.6
            t.SetTextSize(P(sz, sz)); t.SetTextThickness(mm(0.08)); t.SetPosition(P(cx, cyy))
            missing.append(ref)
    if missing:
        print("Beschriftung auf dem Körper (kein Platz daneben):", missing)


def finish():
    if PCBA:   # gleiche Design-Regeln (6 mm Netz, 2 mm L-N) auch für die Variante
        import shutil
        shutil.copyfile(os.path.join(HERE, "x4board.kicad_dru"), os.path.join(HERE, NAME + ".kicad_dru"))
    board = pcbnew.LoadBoard(PLACE)
    if not pcbnew.ImportSpecctraSES(board, SES):
        sys.exit("SES-Import fehlgeschlagen: " + SES)
    gnd = board.FindNet("GND")

    def gnd_zone(layer):
        z = pcbnew.ZONE(board)
        z.SetLayer(layer); z.SetNet(gnd)
        ol = z.Outline(); ol.NewOutline()
        for x, y in [(0.3, 0.3), (W - 0.3, 0.3), (W - 0.3, H - 0.3), (0.3, H - 0.3)]:
            ol.Append(mm(x), mm(y))
        z.SetLocalClearance(mm(0.3)); z.SetMinThickness(mm(0.25))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        z.SetThermalReliefGap(mm(0.4)); z.SetThermalReliefSpokeWidth(mm(0.5))
        board.Add(z)
    gnd_zone(pcbnew.F_Cu)
    gnd_zone(pcbnew.B_Cu)
    board.BuildConnectivity()
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    pcbnew.SaveBoard(OUT, board)
    # Projektdatei (Netzklassen!) von der Platzierung übernehmen – SaveBoard aktualisiert eine vorhandene nicht
    import shutil
    shutil.copyfile(PLACE.replace(".kicad_pcb", ".kicad_pro"), OUT.replace(".kicad_pcb", ".kicad_pro"))
    print("fertig:", OUT)


if __name__ == "__main__":
    {"place": place, "finish": finish}[sys.argv[1] if len(sys.argv) > 1 else "place"]()
