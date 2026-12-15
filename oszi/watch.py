#!/usr/bin/env python3
"""Pollt CH1/CH2 und speichert Aufnahmen mit Aktivität (Spannweite > Schwelle) als .npz-ähnliches JSON."""
import sys, os, time, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hantek import Scope, channel_info, TB_TABLE

dur = float(sys.argv[1]) if len(sys.argv) > 1 else 60
thr = int(sys.argv[2]) if len(sys.argv) > 2 else 12      # Counts (12 = 2,4 V bei 5 V/div)
outdir = sys.argv[3] if len(sys.argv) > 3 else "watch"
os.makedirs(outdir, exist_ok=True)
s = Scope()
st, _ = s.get()
time.sleep(5)
meta = {"tdiv": TB_TABLE[st["HORIZ-TB"]], "ch": [channel_info(st, 0), channel_info(st, 1)], "settings": st}
json.dump(meta, open(f"{outdir}/meta.json", "w"), indent=1)
t0, n, hits = time.time(), 0, 0
while time.time() - t0 < dur:
    try:
        a, b = s.samples(0, tries=10), s.samples(1, tries=10)
    except IOError as e:
        print("err", e); s.drain(); continue
    n += 1
    va = [v for v in a if v > 5] or [0]; vb = [v for v in b if v > 5] or [0]   # <=5: Roll-Lücken ignorieren
    sa, sb = max(va) - min(va), max(vb) - min(vb)
    tag = " <== AKTIVITÄT" if max(sa, sb) > thr else ""
    if tag or n % 20 == 0:
        print(f"{time.time()-t0:6.1f}s  CH1 {min(va):4d}..{max(va):4d}  CH2 {min(vb):4d}..{max(vb):4d}{tag}", flush=True)
    if tag:
        hits += 1
        json.dump({"t": time.time(), "ch1": a, "ch2": b}, open(f"{outdir}/hit_{hits:03d}.json", "w"))
print(f"{n} Aufnahmen, {hits} mit Aktivität")
