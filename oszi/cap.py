# Wartet auf eine neue getriggerte Aufnahme und speichert Screenshot (+PNG). Arg: name
import sys, time, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
X4DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'messungen', 'x4scope')
from hantek import *
name = sys.argv[1]
s = Scope()
first = screenshot(s, None); t0 = time.time()
while time.time() - t0 < 15:
    time.sleep(1); r = screenshot(s, None)
    if r != first: break
time.sleep(0.5)
p = f'{X4DIR}/{name}.bin'
open(p, 'wb').write(screenshot(s, None))
os.system(f'python3 {os.path.dirname(os.path.abspath(__file__))}/render.py {p}')
