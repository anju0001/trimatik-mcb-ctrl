#!/usr/bin/env python3
"""Sammelt N Telegramme per Screenshot (20 ms/div, Trigger Mitte) und dekodiert PWM-Bits.
Annahmen: 40 px/div -> 0,5 ms/px; kurz (~2,5 ms) = 0, lang (~6,5 ms) = 1."""
import sys, os, time, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hantek import Scope
from scr import wait_new, X0, X1, W, CH1_COLOR

MS_PER_PX = 0.5

def edges(raw):
    st = []
    for x in range(X0, X1):
        col = [y for y in range(30, 440) if raw[y * W + x] == CH1_COLOR]
        st.append(bool(col) and min(col) < 120)
    return [(i + X0, st[i]) for i in range(1, len(st)) if st[i] != st[i - 1]]

def levels(raw):
    """Median-Pegel in V: CH1 high, CH1 low, CH2 (Nullmarken y=276/306, 50 px/div, 5 V/div)."""
    import statistics as S
    hi, lo, c2 = [], [], []
    for x in range(X0, X1, 2):
        c = [y for y in range(30, 440) if raw[y * W + x] == CH1_COLOR]
        if c: (hi if min(c) < 120 else lo).append(S.median(c))
        d = [y for y in range(30, 440) if raw[y * W + x] == 250]
        if d: c2.append(S.median(d))
    v = lambda ys, z: round((z - S.median(ys)) / 10, 1) if ys else None
    return v(hi, 276), v(lo, 276), v(c2, 306)

def decode(raw):
    e = edges(raw)
    rises = [x for x, s in e if s]
    falls = [x for x, s in e if not s]
    if not falls:
        return None
    start = falls[0]
    pulses = []
    for r in rises:
        f = next((f for f in falls if f > r), None)
        if f is not None:
            pulses.append((r, f - r))
    pre = (rises[0] - start) * MS_PER_PX if rises else None
    bits = "".join("1" if w * MS_PER_PX > 4.5 else "0" for _, w in pulses)
    widths = [round(w * MS_PER_PX, 1) for _, w in pulses]
    period = [round((b[0] - a[0]) * MS_PER_PX, 1) for a, b in zip(pulses, pulses[1:])]
    return dict(pre_ms=pre, bits=bits, widths=widths, period=period)

if __name__ == "__main__":
    n, outdir = int(sys.argv[1]), sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    s = Scope()
    for k in range(1, n + 1):
        raw = wait_new(s)
        if raw is None:
            print("Timeout"); continue
        open(f"{outdir}/tel_{k:03d}.bin", "wb").write(raw)
        d = decode(raw) or dict(pre_ms=None, bits="", widths=[])
        d["t"] = time.strftime("%H:%M:%S")
        d["levels"] = levels(raw)
        json.dump(d, open(f"{outdir}/tel_{k:03d}.json", "w"))
        print(f"{d['t']} #{k:2d} pre={d['pre_ms']}ms  bits={d['bits']} ({len(d['bits'])})  pegel={d['levels']}  widths={d['widths']}", flush=True)
