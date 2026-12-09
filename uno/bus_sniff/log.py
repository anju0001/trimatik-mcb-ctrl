# Liest bus_sniff vom Uno, gruppiert je Zyklus (Start bei "00?" vor 0F 7F bzw. >300 ms Pause), Zeitstempel, markiert Neues.
import sys, time, os
dev, out = sys.argv[1], sys.argv[2]
os.system(f'stty -F {dev} 115200 raw -echo -hupcl')
f = open(dev, 'rb', buffering=0); L = open(out, 'a', buffering=1)
L.write(f'# Start {time.strftime("%H:%M:%S")}\n')
buf = b''; cyc = []; last = 0; seen = set(); prevkey = None
def flush():
    global cyc, prevkey
    if not cyc: return
    s = ' '.join(f'{c}:{v}' if i == 0 or cyc[i-1][0] != c else v for i, (c, v) in enumerate(cyc))
    key = ' '.join(f'{c}{v}' for c, v in cyc if not v.endswith('?'))
    new = [k for k in key.split() if k not in seen]; seen.update(key.split())
    L.write(f'{time.strftime("%H:%M:%S")} {s}' + ('   <<< neu: ' + ' '.join(new) if new and len(seen) > len(new) else '') + '\n')
    cyc = []
while True:
    ch = f.read(1)
    if not ch: continue
    buf += ch
    if ch != b'\n': continue
    line = buf.decode(errors='replace').strip(); buf = b''
    p = line.split()
    if len(p) != 3 or p[0].startswith('#'): L.write('# ' + line + '\n'); continue
    t = int(p[0])
    if (p[2] == '00?' and p[1] == 'B') or t - last > 300: flush()
    last = t
    if p[2] != '00?': cyc.append((p[1], p[2]))
