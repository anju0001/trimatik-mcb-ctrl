#!/usr/bin/env python3
"""A/B-Kanal (Regelbox <-> Schaltuhr) per Screenshot aufnehmen und als UART 1200 8E1 dekodieren.
Voraussetzung: CH1 = A, CH2 = B, Trigger CH2 fallend ~3,4 V, Modus Normal, Zeitbasis 4 ms/div (TB 19).
Aufruf: ab_cap.py <ausgabeordner> [shift_ms ...]   (Default-Verschiebungen decken ~280 ms ab)
Pro Verschiebung wird auf einen neuen Trigger gewartet, Screenshot gespeichert und dekodiert."""
import sys, os, time, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hantek import Scope, screenshot, TB_TABLE

W = 800
X0, X1 = 16, 784
PX_DIV = 40                       # horizontale Pixel je div (siehe NOTES)
COL = {"A": 35, "B": 250}         # Palettenindex CH1/CH2
BAUD = 1200

def trace(raw, color):
    ys = []
    for x in range(X0, X1):
        col = [y for y in range(30, 440) if raw[y * W + x] == color]
        ys.append(sum(col) / len(col) if col else None)
    return ys

def levels(ys):
    """Pegel H/L je Spalte über Schwelle zwischen den beiden häufigsten y-Clustern."""
    v = sorted(y for y in ys if y is not None)
    if not v:
        return [None] * len(ys)
    lo, hi = v[len(v) // 2], v[-3]                        # Median = Ruhepegel (high), fast-Max = Low; y klein = Spannung hoch
    thr = (lo + hi) / 2
    if hi - lo < 15:                                      # keine Aktivität
        return [1] * len(ys)
    out, last = [], 1
    for y in ys:
        if y is not None:
            last = 1 if y < thr else 0
        out.append(last)
    return out

def uart(bits, t0_ms, ms_px):
    """bits: 0/1 je Spalte. Liefert Liste (t_ms, byte, parity_ok, stop_ok)."""
    bit_px = 1000 / BAUD / ms_px
    res, x = [], 1
    n = len(bits)
    while x < n:
        if bits[x - 1] == 1 and bits[x] == 0:              # Startflanke
            c = lambda k: x + (k + 0.5) * bit_px
            if c(10) >= n:
                break
            smp = [bits[int(round(c(k)))] for k in range(11)]
            if smp[0] != 0:
                x += 1; continue
            data = smp[1:9]
            byte = sum(b << i for i, b in enumerate(data))
            par_ok = (sum(data) + smp[9]) % 2 == 0
            res.append((t0_ms + x * ms_px, byte, par_ok, smp[10] == 1))
            x = int(c(10))                                 # bis Mitte Stoppbit
            while x < n and bits[x] == 0:                  # Break / lange Low-Phase überspringen
                x += 1
        else:
            x += 1
    return res

def wait_new(s, prev, timeout=30):
    t0 = time.time()
    while time.time() - t0 < timeout:
        time.sleep(1.0)
        r = screenshot(s, None)
        if r != prev:
            time.sleep(0.8)
            return screenshot(s, None)
    return None

def decode_raw(raw, shift_ms, tdiv_ms):
    ms_px = tdiv_ms / PX_DIV
    left = shift_ms - (X1 - X0) / 2 * ms_px               # Zeit (rel. Trigger) am linken Rand
    out = {}
    for ch, color in COL.items():
        # Bytes, die am linken Rand angeschnitten sein könnten, verwerfen (ein Zeichen = 11 Bit ≈ 9,2 ms)
        out[ch] = [b for b in uart(levels(trace(raw, color)), left, ms_px) if b[0] > left + 10]
    return out, left, left + (X1 - X0) * ms_px

if __name__ == "__main__":
    outdir = sys.argv[1]
    shifts = [float(a) for a in sys.argv[2:]] or [20, 80, 140, 200, 260]
    os.makedirs(outdir, exist_ok=True)
    s = Scope()
    st, _ = s.get()
    tdiv_ms = TB_TABLE[st["HORIZ-TB"]] * 1000
    prev = screenshot(s, None)
    allbytes = []
    for sh in shifts:
        s.set(**{"HORIZ-TRIGTIME": int(sh * 1e9)})
        time.sleep(0.5)
        prev = screenshot(s, None)
        raw = wait_new(s, prev)
        if raw is None:
            print(f"shift {sh}: kein Trigger"); continue
        open(f"{outdir}/shift_{int(sh):04d}.bin", "wb").write(raw)
        dec, l, r = decode_raw(raw, sh, tdiv_ms)
        print(f"--- shift {sh} ms, Fenster {l:.1f}..{r:.1f} ms")
        for ch in ("B", "A"):
            print(f"  {ch}: " + " ".join(f"{t:6.1f}:{b:02X}{'' if p else '!P'}{'' if so else '!S'}"
                                       for t, b, p, so in dec[ch]))
        allbytes.append({"shift": sh, "win": [l, r], **{ch: dec[ch] for ch in dec}})
    s.set(**{"HORIZ-TRIGTIME": 0})
    json.dump(allbytes, open(f"{outdir}/decoded.json", "w"), indent=1)
