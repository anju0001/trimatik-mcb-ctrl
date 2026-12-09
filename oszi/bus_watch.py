# Dauer-Mitschnitt A/B per Single-Shots (Trigger B fallend), dekodiert, markiert Auffälliges. Args: dauer_s logdatei
import sys, time, json, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
X4DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'messungen', 'x4scope')
from hantek import *
dur, logf = float(sys.argv[1]), sys.argv[2]
s = Scope()
st, _ = s.get()
TB_MS = 20.0; SHIFT_MS = st['HORIZ-TRIGTIME'] / 1e9
def dec(x):
    n = len(x); dt = TB_MS * 1e-3 * 19.2 / n
    if max(x) - min(x) < 30: return []
    thr = (min(x) + max(x)) / 2; hi = [v > thr for v in x]; bit = 1 / 1200 / dt; i = 1; out = []
    while i < n - int(11 * bit):
        if hi[i - 1] and not hi[i]:
            c = lambda k: hi[int(i + (k + 0.5) * bit)]
            if not c(0):
                bits = [c(k) for k in range(1, 9)]; par = c(9); stop = c(10)
                v = sum(b << k for k, b in enumerate(bits)); ok = (sum(bits) + par) % 2 == 0 and stop
                out.append(f'{v:02X}' + ('' if ok else '?')); i += int(10.5 * bit); continue
        i += 1
    return out
seen = set(); t0 = time.time(); k = 0
with open(logf, 'a') as L:
    L.write(f'# Start {time.strftime("%H:%M:%S")}\n')
    while time.time() - t0 < dur:
        try:
            press(s, KEY_SINGLE); armed = False
            for i in range(60):
                time.sleep(0.2); st, _ = s.get()
                if st['TRIG-STATE'] not in (0, 5): armed = True
                elif armed: break
            time.sleep(0.2)
            a = s.samples(0, tries=5); b = s.samples(1, tries=5)
        except Exception as e:
            time.sleep(1); continue
        B, A = dec(a), dec(b); k += 1
        flags = []
        if any(x.startswith('3F') for x in B): flags.append('STOERUNG-3F')
        for j in range(len(B) - 1):
            if B[j] in ('0F', '1F', '3F'):
                key = B[j] + ' ' + B[j + 1].rstrip('?')
                if key not in seen: seen.add(key); flags.append('NEU ' + key)
        if A: flags.append('A-AKTIV')
        line = f'{time.strftime("%H:%M:%S")} B: {" ".join(B)} | A: {" ".join(A)}' + ('  <<< ' + ', '.join(flags) if flags else '')
        L.write(line + '\n'); L.flush()
        if flags: print(line, flush=True)
