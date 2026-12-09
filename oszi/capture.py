#!/usr/bin/env python3
"""Liest Einstellungen + Kurven aller aktiven Kanäle und schreibt CSV (Zeit, Volt, Rohwert)."""
import sys, os, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hantek import DSO, parse_inf, decode_settings, channel_info, TB_TABLE

out = sys.argv[1] if len(sys.argv) > 1 else time.strftime("capture_%Y%m%d_%H%M%S")
d = DSO()
layout = parse_inf(d.read_file("/protocol.inf").decode())
# Kurven zuerst: nach Panel-Lock (Settings) liefert das Gerät ~5 s lang keine Samples.
raws = {}
for ch in (0, 1):
    try:
        raws[ch] = d.samples(ch, tries=3)
    except IOError:
        raws[ch] = None          # Kanal aus oder keine Daten
st, _ = decode_settings(d.settings_raw(), layout)
tdiv = TB_TABLE[st["HORIZ-TB"]]
meta = {"tdiv": tdiv, "settings": st, "channels": {}}
for ch in (0, 1):
    ci = channel_info(st, ch)
    meta["channels"][f"CH{ch+1}"] = ci
    if not ci["on"]:
        continue
    raw = raws[ch]
    if raw is None:
        raw = d.samples(ch)
    dt = 20 * tdiv / len(raw)      # 20 div horizontal laut Wiki -> zu verifizieren
    with open(f"{out}_CH{ch+1}.csv", "w") as f:
        f.write("t_s,volt,raw\n")
        for i, r in enumerate(raw):
            # Volt = (raw - pos)/25 * V/div  (Skalierung per Screenshot/Messwerten zu verifizieren)
            f.write(f"{i*dt:.9g},{(r - ci['pos'])/25*ci['vdiv']:.4g},{r}\n")
    print(f"CH{ch+1}: {len(raw)} Samples, {ci['vdiv']} V/div, dt={dt:.3g}s -> {out}_CH{ch+1}.csv")
json.dump(meta, open(f"{out}_meta.json", "w"), indent=1)
