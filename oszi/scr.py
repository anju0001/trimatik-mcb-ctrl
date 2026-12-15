#!/usr/bin/env python3
"""Telegramm aus Screenshots: wartet auf neue getriggerte Aufnahme (Normal-Modus), dekodiert CH1-Spur."""
import sys, os, time, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hantek import *

W, H = 800, 480
X0, X1 = 16, 784              # Plotfläche horizontal (16 div)
CH1_COLOR = 35

def trace(raw, color=CH1_COLOR):
    """Pro Spalte mittlere y-Position der Farbe (None, wenn nicht vorhanden)."""
    ys = []
    for x in range(X0, X1):
        col = [y for y in range(30, 440) if raw[y * W + x] == color]
        ys.append(sum(col) / len(col) if col else None)
    return ys

def wait_new(s, timeout=60):
    first = screenshot(s, None)
    t0 = time.time()
    while time.time() - t0 < timeout:
        time.sleep(1.5)
        r = screenshot(s, None)
        if r != first and sum(1 for x in range(X0, X1, 8) if any(r[y*W+x] == CH1_COLOR for y in range(30, 440))) > 80:
            time.sleep(1.0)
            return screenshot(s, None)
    return None

if __name__ == "__main__":
    out = sys.argv[1]
    s = Scope()
    raw = wait_new(s)
    if raw is None:
        sys.exit("kein neuer Trigger")
    open(out + ".bin", "wb").write(raw)
    ys = trace(raw)
    st, _ = s.get()
    json.dump({"ys": ys, "settings": st}, open(out + ".json", "w"))
    print("".join("." if y is None else ("H" if y < 120 else ("L" if y > 140 else "?")) for y in ys[::4]))
