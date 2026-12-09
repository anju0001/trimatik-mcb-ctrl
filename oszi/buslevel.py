# Pegel A (CH1) / B (CH2): Nullpunkt per GND-Kopplung, dann Single-Shot DC; Hoch/Tief aus Perzentilen. Arg: name
import sys, time, json, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
X4DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'messungen', 'x4scope')
from hantek import *
VB = {5: 1.0, 6: 2.0, 7: 5.0, 8: 10.0}
name = sys.argv[1]
s = Scope()
def single():
    for att in range(4):
        press(s, KEY_SINGLE); armed = False
        for i in range(80):
            time.sleep(0.25); st, _ = s.get()
            if st['TRIG-STATE'] not in (0, 5): armed = True
            elif armed: break
        time.sleep(0.3)
        try: return s.samples(0, tries=5), s.samples(1, tries=5)
        except IOError: time.sleep(2)
    raise IOError('kein Single-Shot')
out = {}
for vb in (6, 7):
    s.set(**{'VERT-CH1-VB': vb, 'VERT-CH2-VB': vb})
    s.set(**{'VERT-CH1-COUP': 2, 'VERT-CH2-COUP': 2}); time.sleep(1)
    st, _ = s.get(); press(s, KEY_RUNSTOP); time.sleep(1.5)
    try: z1, z2 = s.samples(0, tries=5), s.samples(1, tries=5)
    except IOError: z1 = z2 = None
    press(s, KEY_RUNSTOP); time.sleep(0.5)
    s.set(**{'VERT-CH1-COUP': 0, 'VERT-CH2-COUP': 0}); time.sleep(1)
    a, b = single()
    out[vb] = {'z1': z1, 'z2': z2, 'a': a, 'b': b}
    for nm, z, x in (('A/CH1', z1, a), ('B/CH2', z2, b)):
        zz = sum(z) / len(z) if z else float('nan')
        xs = sorted(x); n = len(xs)
        hi = sum(xs[int(n * .8):int(n * .98)]) / len(xs[int(n * .8):int(n * .98)])
        lo = sum(xs[int(n * .01):int(n * .04)]) / len(xs[int(n * .01):int(n * .04)])
        k = VB[vb] / 25
        print(f'{VB[vb]:4} V/div {nm}: Null {zz:6.1f}  Ruhe {(hi - zz) * k:5.2f} V  Low {(lo - zz) * k:5.2f} V  (roh min {min(x)} max {max(x)})')
json.dump(out, open(f'{X4DIR}/{name}.json', 'w'))
