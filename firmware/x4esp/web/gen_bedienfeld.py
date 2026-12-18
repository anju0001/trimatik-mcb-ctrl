#!/usr/bin/env python3
"""Erzeugt bedienfeld.svg: schematische Zeichnung des Trimatik-MC/B-Bedienfelds (linkes Modul: Schaltuhr, S1-S6,
LEDs, Pumpenschalter, Prüfschalter). Eigene Zeichnung nach Fotos, kein Logo.

Veränderliche Teile haben feste IDs, die Web-UI setzt sie per JavaScript (siehe bedienfeld_vorschau.html):
  s1..s6        Zeigergruppe des Knopfs, Attribut data-cx/data-cy = Drehpunkt; Winkel per setKnob()
  led_gn, led_rt  LED (Klasse "on" = leuchtet)
  lcd_dN_X      7-Segment-Ziffer N (0..3), Segment X (a..g); lcd_colon; lcd_unit (°C-Zeichen)
  lcd_day1..7   Tagesdreiecke
  lcd_kK_auf, lcd_kK_ab, lcd_kK_b1..b4   Kanal K (0 HK A, 1 HK B mit Mischer, 2 WW, 3 Zirk.): ↑ Einschaltzeit
                gesetzt, ↓ Ausschaltzeit gesetzt, Balken = NUMMER des gewählten Schaltzeitraums (1..4, Betriebsanleitung S. 14)
  Normalanzeige des LCD: Kesseltemperatur ("43 c"); Tagesdreieck = Tag aktiviert
  pump_a, pump_b  Wippe der Pumpenschalter (Klasse "ab" = Abschalt, sonst Automatik)

Winkel der Knöpfe (0° = oben, im Uhrzeigersinn) je Code 0..15: siehe knob_angle(), gleiche Formel im JS.
Aufruf: python3 gen_bedienfeld.py  (schreibt bedienfeld.svg neben dieses Skript)
"""
import math
import os

W, H = 900, 400
out = []


def a(s):
    out.append(s)


def pol(cx, cy, r, deg):
    t = math.radians(deg)
    return cx + r * math.sin(t), cy - r * math.cos(t)


# --- Knopfskalen: Winkel je Code (muss mit knobAngle() im JS übereinstimmen) -----------------------------------
def knob_angle(n, code):
    if n in (1, 2, 5, 6):            # 16 Stellungen gleichmäßig über 300°
        return -150 + code * 20
    if n == 3:                       # 0 = aus, Anschlag spiegelbildlich zu 60; 1..15 = 32..60 °C
        return -160 if code == 0 else -140 + (code - 1) * 300 / 14
    if n == 4:                       # 0..5 Programme oben, 6..15 Diagnose 1..10 rundherum
        return -56.25 + code * 22.5
    return 0


KNOBS = {  # n: (cx, cy, Beschriftungen {code: text})
    1: (420, 95, {0: "−7", 3: "4", 7: "N", 12: "5", 15: "8+"}),
    2: (530, 95, {0: "−9", 3: "6", 9: "N", 12: "3", 15: "6+"}),
    3: (640, 95, {1: "32", 5: "40", 10: "50", 15: "60", 0: "0"}),
    4: (420, 290, {6 + i: str(i + 1) for i in range(10)}),
    5: (530, 290, {0: "0,2", 2: "0,6", 4: "0,8", 6: "1,0", 8: "1,2", 11: "1,8", 13: "2,2", 15: "2,6"}),
    6: (640, 290, {0: "−12", 4: "0", 8: "12", 11: "21", 15: "33"}),
}
R_KNOB = 24


def icon_sun(x, y, s=1.0, col="#333"):
    g = [f'<circle cx="{x}" cy="{y}" r="{3.2*s}" fill="none" stroke="{col}" stroke-width="1.4"/>']
    for k in range(8):
        x1, y1 = pol(x, y, 5 * s, k * 45)
        x2, y2 = pol(x, y, 7.5 * s, k * 45)
        g.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="{col}" stroke-width="1.3"/>')
    return "".join(g)


def icon_moon(x, y, s=1.0, col="#333"):
    r = 6 * s
    return (f'<path d="M{x+2*s:.1f},{y-r:.1f} A{r:.1f},{r:.1f} 0 1 0 {x+2*s:.1f},{y+r:.1f} '
            f'A{r*1.7:.1f},{r*1.7:.1f} 0 0 1 {x+2*s:.1f},{y-r:.1f} Z" fill="{col}"/>')


def icon_tap(x, y, s=1.0, col="#333"):
    """Wasserhahn, kräftig: Rohr mit gebogenem Auslauf, Ventilstange mit Griff, Tropfen."""
    w = 2.8 * s
    return (f'<path d="M{x-8*s:.1f},{y-1*s:.1f} h{10*s:.1f} q{4*s:.1f},0 {4*s:.1f},{4*s:.1f} v{2.5*s:.1f}" fill="none" '
            f'stroke="{col}" stroke-width="{w:.1f}" stroke-linecap="butt"/>'
            f'<line x1="{x-3*s:.1f}" y1="{y-1*s:.1f}" x2="{x-3*s:.1f}" y2="{y-6*s:.1f}" stroke="{col}" stroke-width="{2.2*s:.1f}"/>'
            f'<line x1="{x-7*s:.1f}" y1="{y-6.5*s:.1f}" x2="{x+1*s:.1f}" y2="{y-6.5*s:.1f}" stroke="{col}" '
            f'stroke-width="{2.2*s:.1f}" stroke-linecap="round"/>')


def icon_auto(x, y, s=1.0, col="#222"):
    """Automatik: offener Kreis mit Pfeilspitze, kräftig."""
    r = 6.5 * s
    x1, y1 = pol(x, y, r, 40)
    x2, y2 = pol(x, y, r, 340)
    tip = pol(x, y, r, 340)
    return (f'<path d="M{x1:.1f},{y1:.1f} A{r:.1f},{r:.1f} 0 1 1 {x2:.1f},{y2:.1f}" fill="none" stroke="{col}" '
            f'stroke-width="{2.4*s:.1f}"/>'
            f'<path d="M{tip[0]-1*s:.1f},{tip[1]-4.5*s:.1f} L{tip[0]+4.5*s:.1f},{tip[1]+1*s:.1f} L{tip[0]-3*s:.1f},{tip[1]+2.5*s:.1f} Z" '
            f'fill="{col}"/>')


def icon_hand(x, y, s=1.0, col="#222"):
    """Provisorischer Betrieb: Hand."""
    g = [f'<rect x="{x-5*s:.1f}" y="{y-1*s:.1f}" width="{10*s:.1f}" height="{8*s:.1f}" rx="{3*s:.1f}" fill="{col}"/>']
    for k, hgt in enumerate((6, 8, 8, 6)):
        g.append(f'<rect x="{x-5*s+k*2.6*s:.1f}" y="{y-1*s-hgt*s:.1f}" width="{2*s:.1f}" height="{hgt*s+2*s:.1f}" rx="{1*s:.1f}" fill="{col}"/>')
    g.append(f'<rect x="{x+4*s:.1f}" y="{y+0.5*s:.1f}" width="{4.5*s:.1f}" height="{2.2*s:.1f}" rx="1" fill="{col}" '
             f'transform="rotate(-35 {x+4*s:.1f} {y+1.5*s:.1f})"/>')
    return "".join(g)


def icon_sweep(x, y, s=1.0, col="#222"):
    """Schornsteinfeger sinnbildlich: schräg stehende Leiter mit Zylinder obendrauf."""
    ang = 25                     # Neigung gegen die Senkrechte
    dx, dy = math.sin(math.radians(ang)), -math.cos(math.radians(ang))
    L, gap = 26 * s, 5 * s
    nx, ny = -dy, dx             # quer zur Leiter
    g = []
    for o in (0, gap):
        x1, y1 = x + nx * o, y + ny * o
        g.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x1+dx*L:.1f}" y2="{y1+dy*L:.1f}" stroke="{col}" stroke-width="{1.8*s:.1f}"/>')
    for k in range(1, 6):
        t = k * L / 6
        g.append(f'<line x1="{x+dx*t:.1f}" y1="{y+dy*t:.1f}" x2="{x+dx*t+nx*gap:.1f}" y2="{y+dy*t+ny*gap:.1f}" '
                 f'stroke="{col}" stroke-width="{1.4*s:.1f}"/>')
    # Zylinder links neben der Leiter, im oberen Drittel, aufrecht
    t = L * 0.72
    hx, hy = x + dx * t - nx * 7 * s, y + dy * t - ny * 7 * s
    g.append(f'<rect x="{hx-5.5*s:.1f}" y="{hy:.1f}" width="{11*s:.1f}" height="{2*s:.1f}" fill="{col}"/>'
             f'<rect x="{hx-3.3*s:.1f}" y="{hy-7*s:.1f}" width="{6.6*s:.1f}" height="{7.5*s:.1f}" fill="{col}"/>')
    return "".join(g)


def icon_flake(x, y, s=1.0, col="#1f5fbf"):
    """Schneeflocke: 6 dünne Arme mit V-Ästen, Mitte offen."""
    g = []
    for k in range(6):
        x1, y1 = pol(x, y, 1.6 * s, k * 60)
        x2, y2 = pol(x, y, 7 * s, k * 60)
        g.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="{col}" stroke-width="1.2"/>')
        for r0, ln in ((4.2, 2.6), (2.6, 1.8)):
            mx, my = pol(x, y, r0 * s, k * 60)
            for d in (-50, 50):
                ex, ey = pol(mx, my, ln * s, k * 60 + d)
                g.append(f'<line x1="{mx:.1f}" y1="{my:.1f}" x2="{ex:.1f}" y2="{ey:.1f}" stroke="{col}" stroke-width="1"/>')
    return "".join(g)


def icon_sunred(x, y, s=1.0, col="#c8281e"):
    """Sonne: gefüllte Scheibe mit 12 kurzen, kräftigen Strahlen."""
    g = [f'<circle cx="{x}" cy="{y}" r="{3.4*s:.1f}" fill="{col}"/>']
    for k in range(12):
        x1, y1 = pol(x, y, 4.6 * s, k * 30)
        x2, y2 = pol(x, y, 7 * s, k * 30)
        g.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="{col}" stroke-width="1.5"/>')
    return "".join(g)


def icon_cross(x, y, s=1.0, col="#333"):
    """Eisernes Kreuz (Heizkreis B mit Mischer): Arme innen schmal, außen breit, gerade abgeschnitten."""
    arm = [(-1.3, -1.3), (1.3, -1.3), (3.8, -7), (-3.8, -7)]
    g = []
    for k in range(4):
        c, sn = math.cos(math.radians(k * 90)), math.sin(math.radians(k * 90))
        pts = " ".join(f"{x + s*(px*c - py*sn):.1f},{y + s*(px*sn + py*c):.1f}" for px, py in arm)
        g.append(f'<polygon points="{pts}" fill="{col}"/>')
    return "".join(g)


def icon_slope(x, y, kind):
    """Kennlinien-Symbole im X/Y-Diagramm: Neigung = Winkelhalbierende mit Doppelpfeil quer (kippen),
    Niveau = zwei Parallelen mit Doppelpfeil quer (verschieben)."""
    st = 'fill="none" stroke="#333" stroke-width="1.4"'
    g = [f'<path d="M{x-8},{y-8} V{y+8} H{x+8}" {st}/>', f'<circle cx="{x-8}" cy="{y+8}" r="1.6" fill="#333"/>']
    if kind == "neigung":
        g.append(f'<line x1="{x-8}" y1="{y+8}" x2="{x+6}" y2="{y-6}" {st}/>')
        ax, ay = x + 1, y - 1            # Doppelpfeil quer zur Linie
    else:
        g.append(f'<line x1="{x-8}" y1="{y+3}" x2="{x+3}" y2="{y-8}" {st}/>')
        g.append(f'<line x1="{x-3}" y1="{y+8}" x2="{x+8}" y2="{y-3}" {st}/>')
        ax, ay = x + 3, y + 3
    d = 4.2
    p1, p2 = (ax - d, ay - d), (ax + d, ay + d)
    g.append(f'<line x1="{p1[0]:.1f}" y1="{p1[1]:.1f}" x2="{p2[0]:.1f}" y2="{p2[1]:.1f}" stroke="#333" stroke-width="1"/>')
    for (px, py), sg in ((p1, -1), (p2, 1)):
        g.append(f'<path d="M{px:.1f},{py:.1f} l{-sg*3.2:.1f},0 M{px:.1f},{py:.1f} l0,{-sg*3.2:.1f}" stroke="#333" stroke-width="1"/>')
    return "".join(g)


# Endanschläge je Knopf (Code, Richtung des Hakens: -1 = zur kleineren, +1 = zur größeren Winkelseite) und dicke Marken
# Füßchen zeigen nach außen, also von der Lücke weg in den Skalenbereich hinein
ENDS = {1: ((0, 1), (15, -1)), 2: ((0, 1), (15, -1)), 3: ((0, 1), (15, -1)), 5: ((0, 1), (15, -1)), 6: ((0, 1), (15, -1))}
THICK = {1: (7,), 2: (9,), 5: (8,), 6: (8,)}


def knob(n):
    cx, cy, labels = KNOBS[n]
    g = []
    ends = dict(ENDS.get(n, ()))
    for c in range(16):
        ang = knob_angle(n, c)
        x1, y1 = pol(cx, cy, R_KNOB + 3, ang)
        if c in ends:   # Endstellung: dicker Strich mit Haken zur Lücke hin
            x2, y2 = pol(cx, cy, R_KNOB + 11, ang)
            x3, y3 = pol(cx, cy, R_KNOB + 11, ang + ends[c] * 13)
            g.append(f'<path d="M{x1:.1f},{y1:.1f} L{x2:.1f},{y2:.1f} L{x3:.1f},{y3:.1f}" fill="none" stroke="#222" '
                     f'stroke-width="3.4" stroke-linejoin="miter"/>')
            continue
        thick = c in THICK.get(n, ())
        x2, y2 = pol(cx, cy, R_KNOB + (11 if thick else 9 if c in labels else 7), ang)
        g.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="#222" '
                 f'stroke-width="{3.4 if thick else 2}"/>')
    for c, t in labels.items():
        x, y = pol(cx, cy, R_KNOB + 21, knob_angle(n, c))
        g.append(f'<text x="{x:.1f}" y="{y+4:.1f}" class="sk">{t}</text>')
    # Knopf: geriffelter Rand + Kappe; Griffsteg mit weißer Marke an der Zeigerspitze als drehbare Gruppe
    for k in range(24):
        x, y = pol(cx, cy, R_KNOB, k * 15)
        g.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="2.6" fill="#1a1a1a"/>')
    g.append(f'<circle cx="{cx}" cy="{cy}" r="{R_KNOB}" fill="#1a1a1a"/>')
    g.append(f'<circle cx="{cx}" cy="{cy}" r="{R_KNOB-4}" fill="#2b2b2b"/>')
    g.append(f'<g id="s{n}" class="zeiger" data-cx="{cx}" data-cy="{cy}" transform="rotate(0 {cx} {cy})">'
             f'<rect x="{cx-6}" y="{cy-R_KNOB+1}" width="12" height="{2*R_KNOB-2}" rx="5" fill="#3d3d3d" stroke="#111"/>'
             f'<rect x="{cx-2.5}" y="{cy-R_KNOB+3}" width="5" height="11" rx="1.5" fill="#f4f4f4"/></g>')
    return "".join(g)


def seg_digit(i, x, y, w=24, h=44, t=5.5):
    """7-Segment-Ziffer (Sechseck-Segmente), leicht kursiv wie im LCD."""
    sk, gp = 0.12, 0.45
    def P(px, py):
        return f"{x + px + (h - py) * sk:.1f},{y + py:.1f}"
    def hor(yc):
        return [(gp + t / 2, yc), (gp + t, yc - t / 2), (w - gp - t, yc - t / 2), (w - gp - t / 2, yc),
                (w - gp - t, yc + t / 2), (gp + t, yc + t / 2)]
    def ver(xc, y1, y2):
        return [(xc, y1 + gp + t / 2), (xc + t / 2, y1 + gp + t), (xc + t / 2, y2 - gp - t), (xc, y2 - gp - t / 2),
                (xc - t / 2, y2 - gp - t), (xc - t / 2, y1 + gp + t)]
    m = h / 2
    segs = {"a": hor(0), "b": ver(w, 0, m), "c": ver(w, m, h), "d": hor(h), "e": ver(0, m, h), "f": ver(0, 0, m),
            "g": hor(m)}
    return "".join(f'<polygon id="lcd_d{i}_{k}" class="seg" points="{" ".join(P(*p) for p in pts)}"/>'
                   for k, pts in segs.items())


def clock():
    g = []
    x0, y0, w, h = 30, 40, 300, 300
    g.append(f'<rect x="{x0-12}" y="{y0-12}" width="{w+24}" height="{h+24}" rx="26" fill="#c9c6bf"/>')
    g.append(f'<rect x="{x0}" y="{y0}" width="{w}" height="{h}" rx="10" fill="#e4e2dc" stroke="#9a978f" stroke-width="2"/>')
    # Tageszahlen
    for d in range(7):
        g.append(f'<text x="{x0+42+d*19}" y="{y0+28}" class="tag">{d+1}</text>')
    # LCD
    lx, ly, lw, lh = x0 + 30, y0 + 40, 160, 100
    g.append(f'<rect x="{lx-4}" y="{ly-4}" width="{lw+8}" height="{lh+8}" rx="3" fill="#6f6c66"/>')
    g.append(f'<rect x="{lx}" y="{ly}" width="{lw}" height="{lh}" fill="#c8cdb8"/>')
    for d in range(7):
        tx = x0 + 45 + d * 19
        g.append(f'<polygon id="lcd_day{d+1}" class="seg" points="{tx-4},{ly+12} {tx+4},{ly+12} {tx},{ly+5}"/>')
    for i in range(4):
        g.append(seg_digit(i, lx + 8 + i * 33 + (8 if i >= 2 else 0), ly + 17))
    g.append(f'<g id="lcd_colon" class="seg"><rect x="{lx+80}" y="{ly+30}" width="4" height="4"/>'
             f'<rect x="{lx+78}" y="{ly+46}" width="4" height="4"/></g>')
    g.append(f'<text id="lcd_unit" class="seg lcdunit" x="{lx+148}" y="{ly+58}">c</text>')
    # Je Kanal unten im LCD: ↑ (Einschaltzeit gesetzt), 1-4 Balken (Nummer des gewählten Schaltzeitraums), ↓ (Ausschaltzeit gesetzt)
    # Pfeile ↑ ↓ dicht beieinander, dazwischen bis zu 4 feine waagrechte Striche übereinander; Pfeilhöhe = 4 Striche,
    # der erste Strich liegt oben
    yt, ah = ly + lh - 17, 13          # Oberkante und Höhe der Pfeile
    for k in range(4):
        bx = x0 + 32.5 + k * 42           # Mitte genau über der Kanaltaste
        g.append(f'<path id="lcd_k{k}_auf" class="seg" d="M{bx},{yt} l3,4 h-2 v{ah-4} h-2 v{-(ah-4)} h-2 Z"/>')
        for j in range(4):
            g.append(f'<rect id="lcd_k{k}_b{j+1}" class="seg" x="{bx+4.5}" y="{yt+0.5+j*3.6:.1f}" width="7" height="1.3"/>')
        g.append(f'<path id="lcd_k{k}_ab" class="seg" d="M{bx+16},{yt+ah} l3,-4 h-2 v{-(ah-4)} h-2 v{ah-4} h-2 Z"/>')
    # Drehknopf der Uhr
    g.append(f'<path d="M{x0+218},{y0+58} q22,-14 44,0" fill="none" stroke="#333" stroke-width="1.6"/>'
             f'<text x="{x0+210}" y="{y0+72}" class="sk">−</text><text x="{x0+266}" y="{y0+72}" class="sk">+</text>')
    g.append(f'<circle cx="{x0+240}" cy="{y0+88}" r="22" fill="#2a2a2a"/><circle cx="{x0+240}" cy="{y0+88}" r="17" fill="#3a3a3a"/>'
             f'<g id="dreh" data-cx="{x0+240}" data-cy="{y0+88}"><circle cx="{x0+240}" cy="{y0+77}" r="3" fill="#8a8a8a"/></g>')
    # Kanalsymbole
    by = y0 + 160
    g.append(f'<rect x="{x0+22}" y="{by-12}" width="175" height="24" rx="5" fill="#dcdad3" stroke="#b5b2aa"/>')
    ix = [x0 + 42 + k * 42 for k in range(4)]
    g.append(f'<g stroke="#333" stroke-width="1.5" fill="none"><rect x="{ix[0]-7}" y="{by-5}" width="14" height="10"/>'
             + "".join(f'<line x1="{ix[0]-4+3*j}" y1="{by-5}" x2="{ix[0]-4+3*j}" y2="{by+5}"/>' for j in range(4)) + "</g>")
    g.append(icon_cross(ix[1], by))
    g.append(icon_tap(ix[2], by + 1, 0.9))
    # Zirkulation: Kreis, quer halbiert durch einen Strich, der in der Mitte zur Spitze auf 12 Uhr hochgezogen ist
    g.append(f'<circle cx="{ix[3]}" cy="{by}" r="6.5" fill="none" stroke="#333" stroke-width="1.8"/>'
             f'<path d="M{ix[3]-6.1},{by+2.5} L{ix[3]},{by-4} L{ix[3]+6.1},{by+2.5}" fill="none" stroke="#333" '
             f'stroke-width="1.8" stroke-linejoin="miter"/>')
    # Tasten rot/blau
    for k in range(4):
        g.append(f'<circle cx="{ix[k]}" cy="{y0+200}" r="12" fill="#c8402e" stroke="#8a2a1e"/>')
        g.append(f'<circle cx="{ix[k]}" cy="{y0+240}" r="12" fill="#2f78c4" stroke="#1d4f86"/>')
        # „beide Tasten zusammen“ (Schaltzeitraum wählen): mit einer Maus nicht anders drückbar
        g.append(f'<g class="plus"><rect x="{ix[k]-7}" y="{y0+214}" width="14" height="12" rx="4" fill="#efeee9" stroke="#8d8a83"/>'
                 f'<path d="M{ix[k]-3.5},{y0+220} h7 M{ix[k]},{y0+216.5} v7" stroke="#333" stroke-width="1.5"/></g>')
    # rechte Tastenspalte
    rx = x0 + 262
    for yy, sym in ((y0 + 140, "gs"), (y0 + 185, "uhr"), (y0 + 230, "17")):
        g.append(f'<circle cx="{rx}" cy="{yy}" r="14" fill="#efeee9" stroke="#8d8a83" stroke-width="1.5"/>')
        if sym == "gs":
            g.append(f'<path d="M{rx-8},{yy-5} L{rx-1},{yy} L{rx-8},{yy+5} Z M{rx+8},{yy-5} L{rx+1},{yy} L{rx+8},{yy+5} Z" fill="#333"/>'
                     f'<line x1="{rx}" y1="{yy-7}" x2="{rx}" y2="{yy+7}" stroke="#333" stroke-width="1.4"/>')
        elif sym == "uhr":
            g.append(f'<circle cx="{rx}" cy="{yy}" r="7" fill="none" stroke="#333" stroke-width="1.6"/>'
                     f'<path d="M{rx},{yy-4} V{yy} H{rx+4}" fill="none" stroke="#333" stroke-width="1.4"/>')
        else:
            g.append(f'<text x="{rx}" y="{yy+4}" class="taste">1-7</text>')
    g.append(f'<circle cx="{rx-38}" cy="{y0+218}" r="12" fill="#efeee9" stroke="#8d8a83" stroke-width="1.5"/>'
             f'<text x="{rx-38}" y="{y0+223}" class="taste" style="font-size:14px">?</text>')
    return "".join(g)


def program_symbols(cx, cy):
    """Symbolpaare über S4: oben Einschaltzeit (rot), unten Ausschaltzeit (blau), je Programm 0..5."""
    top = ["flake", "sun", "sun", "sun", "moon", "tap"]
    bot = ["flake", "flake", "moon", "sun", "moon", "flake"]
    g = []
    for c in range(6):
        ang = knob_angle(4, c)
        x = cx + (c - 2.5) * 19
        xr, yr = pol(cx, cy, R_KNOB + 12, ang)
        g.append(f'<line x1="{x:.1f}" y1="{cy-62}" x2="{xr:.1f}" y2="{yr:.1f}" stroke="#222" stroke-width="2.2"/>')
        for row, kind in ((0, top[c]), (1, bot[c])):
            y = cy - 88 + row * 17
            col = "#c8281e" if row == 0 else "#1f5fbf"
            if kind == "flake":
                g.append(icon_flake(x, y, 1.0, col))
            elif kind == "sun":
                g.append(icon_sunred(x, y, 1.0, col))
            elif kind == "moon":
                g.append(icon_moon(x - 1, y, 1.15, col))
            else:
                g.append(icon_tap(x + 1, y + 1, 0.95, col))
    return "".join(g)


def hits():
    """Unsichtbare Bedienflächen (größer als das Gezeichnete), Ansteuerung in bedienung.js."""
    x0, y0 = 30, 40
    ix = [x0 + 42 + k * 42 for k in range(4)]
    kan = ["Heizkreis", "Mischerkreis", "Warmwasser", "Zirkulation"]
    kn = ["Raumtemperatur normal", "Raumtemperatur reduziert", "Warmwasser", "Programmwahl", "Neigung", "Niveau"]
    g = []

    def c(id_, x, y, r, name, role="button"):
        g.append(f'<circle id="{id_}" class="hit" cx="{x}" cy="{y}" r="{r}" tabindex="0" role="{role}" aria-label="{name}"/>')

    def ring(id_, x, y, r):   # Markierung „gedrückt“, genau um die gezeichnete Taste; die Trefferfläche darf größer sein
        g.append(f'<circle id="{id_}" class="ring" cx="{x}" cy="{y}" r="{r}"/>')
    for n in KNOBS:
        g.append(f'<circle id="r_s{n}" class="ring gewaehlt" cx="{KNOBS[n][0]}" cy="{KNOBS[n][1]}" r="{R_KNOB+2}"/>')
        c(f"h_s{n}", KNOBS[n][0], KNOBS[n][1], 34, f"{kn[n-1]} (S{n})", "slider")
    for k in range(4):
        c(f"h_rot{k}", ix[k], y0 + 197, 17, f"{kan[k]}: Einschaltzeit (rote Taste)")
        c(f"h_blau{k}", ix[k], y0 + 243, 17, f"{kan[k]}: Ausschaltzeit (blaue Taste)")
        ring(f"r_rot{k}", ix[k], y0 + 200, 12.5)
        ring(f"r_blau{k}", ix[k], y0 + 240, 12.5)
        g.append(f'<rect id="h_beide{k}" class="hit" x="{ix[k]-15}" y="{y0+211}" width="30" height="18" rx="5" tabindex="0" role="button" '
                 f'aria-label="{kan[k]}: Schaltzeitraum wählen (rote und blaue Taste zusammen)"/>')
    c("h_dreh", x0 + 240, y0 + 88, 34, "Drehknopf der Schaltuhr", "slider")
    c("h_werk", x0 + 262, y0 + 140, 18, "Schaltzeiten auf Werkseinstellung")
    c("h_uhr", x0 + 262, y0 + 185, 18, "Uhrzeit anzeigen")
    c("h_tag", x0 + 262, y0 + 230, 18, "Wochentag wählen")
    c("h_frage", x0 + 224, y0 + 218, 16, "Temperaturen abfragen")
    g.append('<rect id="h_sfeger" class="hit" x="800" y="212" width="58" height="62" tabindex="0" role="button" '
             'aria-label="Schornsteinfeger-Prüfschalter (nur an der Anlage)"/>')
    ring("r_uhr", x0 + 262, y0 + 185, 14)
    ring("r_tag", x0 + 262, y0 + 230, 14)
    ring("r_frage", x0 + 224, y0 + 218, 12)
    for i, x in (("a", 795), ("b", 831)):
        g.append(f'<rect id="r_pump_{i}" class="ring gewaehlt" x="{x+1}" y="53" width="32" height="54" rx="3"/>')
        g.append(f'<rect id="h_pump_{i}" class="hit" x="{x}" y="52" width="34" height="56" tabindex="0" role="switch" '
                 f'aria-label="Heizkreisschalter {i.upper()}"/>')
    return "".join(g)


def rocker(id_, x, y):
    return (f'<rect x="{x}" y="{y}" width="34" height="56" rx="3" fill="#111"/>'
            f'<g id="{id_}" class="wippe"><rect class="oben" x="{x+4}" y="{y+4}" width="26" height="23" rx="2"/>'
            f'<rect class="unten" x="{x+4}" y="{y+29}" width="26" height="23" rx="2"/></g>')


def main():
    a(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" '
      'font-family="DejaVu Sans, Arial, sans-serif">')
    a('<title>Trimatik-MC/B Bedienfeld (schematisch)</title>')
    a('<style>'
      '.sk{font-size:11px;text-anchor:middle;fill:#222}'
      '.tag{font-size:13px;font-weight:bold;text-anchor:middle;fill:#222}'
      '.taste{font-size:11px;font-weight:bold;text-anchor:middle;fill:#222}'
      '.lbl{font-size:12px;font-weight:bold;fill:#222}'
      '.seg{fill:#1d2118;opacity:.08}.seg.on{opacity:.9}'
      '.segline{fill:none;stroke:#1d2118;stroke-width:3}'
      '.lcdunit{font-size:16px;font-weight:bold}'
      '.led{fill:#2b2b33}#led_gn.on{fill:#3cdc4a}#led_rt.on{fill:#ff3a2a}'
      # Wechselblinken wie gemessen: je 1,7 s grün und rot (der Status kommt zu selten, um es aus ihm zu zeichnen)
      '.blinkt #led_gn{animation:led_gn 3.4s step-end infinite}.blinkt.rotblinkt #led_rt{animation:led_rt 3.4s step-end infinite}'
      '@keyframes led_gn{0%{fill:#3cdc4a}50%{fill:#2b2b33}}@keyframes led_rt{0%{fill:#2b2b33}50%{fill:#ff3a2a}}'
      '.wippe rect{fill:#2a2a2a}.wippe:not(.ab) .unten{fill:#4a4a4a}.wippe.ab .oben{fill:#4a4a4a}'
      '.hit{fill:#000;fill-opacity:0;stroke:none}.ring{fill:none;stroke:none;pointer-events:none}.ring.an{stroke:#111;stroke-width:3}.ring.gewaehlt.an{stroke:#1668d6;stroke-width:5}'
      '</style>')
    # Gehäuse und Platte
    a(f'<rect x="0" y="0" width="{W}" height="{H}" rx="12" fill="#e2611f"/>')
    a(f'<rect x="10" y="10" width="{W-20}" height="{H-20}" rx="6" fill="#d8d5ce"/>')
    a(f'<line x1="360" y1="182" x2="{W-10}" y2="182" stroke="#aaa69e" stroke-width="2"/>')
    a(clock())
    # Symbole über den Knöpfen
    a(icon_sun(420, 28))
    a(icon_moon(529, 28, 1.3))
    a(icon_tap(640, 30))
    a(program_symbols(420, 290))
    a(icon_slope(530, 212, "neigung"))
    a(icon_slope(640, 212, "niveau"))
    for n in KNOBS:
        a(knob(n))
    # LEDs: links (unter S2) grün, rechts (unter S3) rot
    a('<circle cx="530" cy="160" r="7" fill="#555"/><circle id="led_gn" class="led" cx="530" cy="160" r="5"/>')
    a('<circle cx="640" cy="160" r="7" fill="#555"/><circle id="led_rt" class="led" cx="640" cy="160" r="5"/>')
    # Pumpenschalter HK A / HK B (oben) und Schornsteinfeger-Prüfschalter (unten)
    a('<rect x="715" y="45" width="70" height="70" fill="#ecebe6" stroke="#9a978f"/>')
    a(rocker("pump_a", 795, 52) + rocker("pump_b", 831, 52))
    a(icon_flake(880, 60, 1.0, "#222"))
    a(icon_auto(880, 103))
    a('<text x="812" y="130" class="lbl" text-anchor="middle">ⅢA</text><text x="848" y="130" class="lbl" text-anchor="middle">ⅢB</text>')
    a('<rect x="715" y="215" width="70" height="55" fill="#ecebe6" stroke="#9a978f"/>')
    a('<rect x="800" y="212" width="58" height="62" rx="3" fill="#111"/><rect x="805" y="216" width="48" height="26" rx="2" fill="#2a2a2a"/>'
      '<rect x="805" y="244" width="48" height="26" rx="2" fill="#4a4a4a"/>')
    a(icon_hand(876, 229))
    a(icon_auto(877, 260))
    a(icon_sweep(821.75, 322, 1.25))   # Mitte des Symbols = Mitte des Schalters (x 829)
    a(hits())
    a('</svg>')
    here = os.path.dirname(os.path.abspath(__file__))
    svg = "\n".join(out) + "\n"
    with open(os.path.join(here, "bedienfeld.svg"), "w", encoding="utf-8") as f:
        f.write(svg)
    with open(os.path.join(here, "bedienfeld.js"), encoding="utf-8") as f:
        js = f.read()
    with open(os.path.join(here, "bedienfeld_vorschau.html"), "w", encoding="utf-8") as f:
        f.write(PREVIEW.replace("%SVG%", svg).replace("%JS%", js))
    print(os.path.join(here, "bedienfeld.svg"))


PREVIEW = """<!DOCTYPE html>
<html lang="de"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>Bedienfeld Vorschau</title>
<style>body{font-family:sans-serif;margin:16px;background:#f4f3ef}#bf svg{max-width:100%;height:auto}
.reg{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(220px,100%),1fr));gap:6px 18px;margin-top:12px}
label{display:flex;gap:8px;align-items:center}input[type=range]{flex:1}textarea{width:100%;height:80px}</style>
</head><body>
<div id="bf">%SVG%</div>
<div class="reg" id="reg"></div>
<p>Oder <code>/status.json</code> der Firmware einfügen: <textarea id="json"></textarea></p>
<script>%JS%</script>
<script>
const root = document.getElementById('bf');
const z = { s: [7, 9, 0, 2, 9, 4], pumpen: 0, gruen: true, rot: false, lcd: '43', doppelpunkt: false, grad: true,
            tage: [1, 2, 3, 4, 5, 6, 7], kanaele: [2, 1, 4, 0] };
const reg = document.getElementById('reg');
function regler(name, max, get, set) {
  const l = document.createElement('label');
  l.innerHTML = `<span style="width:90px">${name}</span><input type=range min=0 max=${max} value=${get()}><span></span>`;
  const r = l.querySelector('input'), o = l.querySelector('span:last-child');
  r.oninput = () => { set(+r.value); o.textContent = r.value; bedienfeld(root, z); };
  o.textContent = r.value;
  reg.appendChild(l);
}
for (let i = 0; i < 6; i++) regler('S' + (i + 1), 15, () => z.s[i], v => z.s[i] = v);
regler('Pumpen', 3, () => z.pumpen >> 1, v => z.pumpen = v << 1);
regler('LED grün', 1, () => +z.gruen, v => z.gruen = !!v);
regler('LED rot', 1, () => +z.rot, v => z.rot = !!v);
regler('Anzeige', 99, () => +z.lcd, v => z.lcd = String(v));
regler('Tag (0 = alle)', 7, () => z.tage.length > 1 ? 0 : z.tage[0], v => z.tage = v ? [v] : [1, 2, 3, 4, 5, 6, 7]);
for (let k = 0; k < 4; k++) regler(['HK A', 'HK B', 'WW', 'Zirk.'][k] + ' Zeiträume', 4, () => z.kanaele[k], v => z.kanaele[k] = v);
document.getElementById('json').oninput = e => {
  try { Object.assign(z, zustandAusStatus(JSON.parse(e.target.value))); bedienfeld(root, z); } catch (_) {}
};
bedienfeld(root, z);
</script></body></html>
"""


if __name__ == "__main__":
    main()
