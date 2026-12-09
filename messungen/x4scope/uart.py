# UART-Dekoder 1200 8E1 auf Oszi-Samples (Single-Shot). Args: json key_tb_ms_per_div; dekodiert 'a' und 'b' bei 2 V/div (Schlüssel '6')
import sys, json
d = json.load(open(sys.argv[1])); tb = float(sys.argv[2]); key = sys.argv[3] if len(sys.argv) > 3 else '6'
for ch in ('a', 'b'):
    x = d[key][ch]; n = len(x); dt = tb * 1e-3 * 19.2 / n
    thr = (min(x) + max(x)) / 2; hi = [v > thr for v in x]
    bit = 1 / 1200 / dt; i = 1; out = []
    while i < n - int(11 * bit):
        if hi[i - 1] and not hi[i]:
            c = lambda k: hi[int(i + (k + 0.5) * bit)]
            if not c(0):
                bits = [c(k) for k in range(1, 9)]; par = c(9); stop = c(10)
                v = sum(b << k for k, b in enumerate(bits))
                ok = (sum(bits) + par) % 2 == 0 and stop
                out.append((round((i - n / 2) * dt * 1e3, 1), f'{v:02X}' + ('' if ok else '?')))
                i += int(10.5 * bit); continue
        i += 1
    print(ch.upper(), ' '.join(f'{b}@{t}' for t, b in out))
