# Steuert bus_emu: python3 run.py <dev> <log> <schritt> ...   Schritt = Befehl (z. B. "d 5") oder "w<sek>" (warten + loggen).
# Alle Zeilen mit Hostzeit ins Log (anhängen) und auf stdout; Phasenwechsel als "# >>> ...".
import sys, os, time
dev, out = sys.argv[1], sys.argv[2]
os.system(f'stty -F {dev} 115200 raw -echo -hupcl')
fd = os.open(dev, os.O_RDWR | os.O_NONBLOCK)
L = open(out, 'a', buffering=1)
buf = b''
def log(s):
    line = f'{time.strftime("%H:%M:%S")} {s}'; L.write(line + '\n'); print(line, flush=True)
def pump(sec):
    global buf
    t0 = time.time()
    while time.time() - t0 < sec:
        try: d = os.read(fd, 256)
        except BlockingIOError: d = b''
        if not d: time.sleep(0.02); continue
        buf += d
        while b'\n' in buf:
            l, buf = buf.split(b'\n', 1); log(l.decode(errors='replace').strip())
pump(0.3)
for c in sys.argv[3:]:
    if c[0] == 'w' and c[1:].replace('.', '').isdigit(): pump(float(c[1:]))
    else: os.write(fd, (c + '\n').encode()); log(f'# >>> {c}'); pump(0.4)
