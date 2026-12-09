# N Single-Shots, Rohdaten speichern, Pulse (Start rel. Trigger, Breite in ms) ausgeben. Args: name N [tb_ms_per_div]
import sys, time, json, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
X4DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'messungen', 'x4scope')
from hantek import *
name, N = sys.argv[1], int(sys.argv[2]); tbdiv = float(sys.argv[3]) if len(sys.argv) > 3 else 0.8
s = Scope()
def runs(x, thr):
    out, cur, st = [], None, 0
    for i, v in enumerate(x):
        h = v > thr
        if h != cur:
            if cur is not None: out.append((cur, st, i - st))
            cur, st = h, i
    out.append((cur, st, len(x) - st)); return out
for k in range(N):
    press(s, KEY_SINGLE)
    armed = False
    for i in range(80):
        time.sleep(0.25); st, _ = s.get()
        if st['TRIG-STATE'] not in (0, 5): armed = True
        elif armed: break
    time.sleep(0.3)
    a = s.samples(0, tries=5); b = s.samples(1, tries=5)
    json.dump({'ch1': a, 'ch2': b, 't': time.time()}, open(f'{X4DIR}/{name}_{k}.json', 'w'))
    dt = tbdiv * 1e-3 * 19.2 / len(a)
    line = []
    for nm, x in (('ch1', a), ('ch2', b)):
        lo, hi = min(x), max(x)
        p = [(round((s0 - len(x) / 2) * dt * 1e3, 2), round(n * dt * 1e3, 2)) for h, s0, n in runs(x, (lo + hi) / 2) if h] if hi - lo > 20 else 'flach'
        line.append(f'{nm} lo{lo} hi{hi} {p}')
    print(f'{k} {time.strftime("%H:%M:%S")} | ' + ' | '.join(line), flush=True)
