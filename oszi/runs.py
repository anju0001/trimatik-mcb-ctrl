import sys, json, glob
U = 196
for f in sorted(sum([glob.glob(p) for p in sys.argv[1:]], [])):
    a = json.load(open(f))["ch1"]; st = [x < 58 for x in a]; runs = []; c = st[0]; n = 0
    for x in st:
        if x == c: n += 1
        else: runs.append((c, n)); c = x; n = 1
    runs.append((c, n))
    s = ""
    for i, (low, n) in enumerate(runs):
        ch = "0" if low else "1"
        s += f"[{ch}×{n/U:.1f}]" if i in (0, len(runs) - 1) else ch * round(n / U)
    print(f"{f:30} {s}")
