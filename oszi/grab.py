#!/usr/bin/env python3
"""Normal-Trigger: speichert jede neue (geänderte) Aufnahme. Args: dauer_s outdir [max_hits]"""
import sys, os, time, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hantek import Scope, decode_settings

dur, outdir = float(sys.argv[1]), sys.argv[2]
maxh = int(sys.argv[3]) if len(sys.argv) > 3 else 999
os.makedirs(outdir, exist_ok=True)
s = Scope()
st, _ = s.get()
json.dump(st, open(f"{outdir}/settings.json", "w"), indent=1)
time.sleep(5)
last, k, t0 = None, 0, time.time()
while time.time() - t0 < dur and k < maxh:
    try:
        a = s.samples(0, tries=3)
    except IOError:
        s.drain(); time.sleep(0.3); continue
    if a != last:
        if min(a) < 58:
            try:
                b = s.samples(1, tries=2)
            except IOError:
                b = None
            k += 1
            json.dump({"t": time.time(), "ch1": a, "ch2": b}, open(f"{outdir}/hit_{k:03d}.json", "w"))
            print(f"{time.time()-t0:6.1f}s neue Aufnahme {k}", flush=True)
        last = a
    time.sleep(0.2)
