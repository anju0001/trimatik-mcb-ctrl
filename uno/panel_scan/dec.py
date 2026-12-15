# Dekodiert Log-Abschnitt: python3 dec.py <common-pin> <start-marker>
import os
LOG = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'log.txt')
import sys
com, start = sys.argv[1], sys.argv[2]
on = False
for l in open(LOG):
    if start in l: on = True
    if not on: continue
    if l.startswith('#'):
        print(l.strip())
        if 'fertig' in l: break
        continue
    if not l.startswith('Z'): continue
    pairs = l.split(':', 1)[1].split()
    mine = [p for p in pairs if p.startswith(com + '>') and int(p.split('>')[1]) <= 4]
    c = sum(1 << (int(p.split('>')[1]) - 1) for p in mine)
    other = [p for p in pairs if p not in mine]
    print(l.split(':')[0].strip(), 'code', c, ' '.join(other))
