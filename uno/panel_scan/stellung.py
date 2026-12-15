# Liest die letzte Z-Zeile aus panel_scan/log.txt und gibt die Stellungen S1-S6 im Klartext aus.
import os
LOG = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'log.txt')
import sys
A = {'1': 1, '2': 2, '3': 4, '4': 8}
B = {'15': 1, '14': 2, '13': 4, '12': 8}
NEIG = ['0,2', '0,4', '0,6', '0,7', '0,8', '0,9', '1,0', '1,1', '1,2', '1,4', '1,6', '1,8', '2,0', '2,2', '2,4', '2,6']
PROG = ['Dauernd Abschaltbetrieb', 'Normal/Absenk (Zeitprogramm)', 'Normal/reduziert (Zeitprogramm)',
        'Dauernd Normalbetrieb', 'Dauernd reduzierter Betrieb', 'nur Trinkwasser'] + [f'Diagnose {i}' for i in range(1, 11)]
def rel(v): return 'N' if v == 0 else f'{v:+d}'
z = [l for l in open(LOG) if l.startswith('Z ')][-1]
pairs = z.split(':', 1)[1].split()
def code(row, grp):
    return sum(grp[p.split('>')[1]] for p in pairs if p.split('>')[0] == row and p.split('>')[1] in grp)
s1, s2, s3 = code('16', A), code('10', A), code('5', A)
s4, s5, s6 = code('16', B), code('10', B), code('11', B)
print(z.strip())
print(f'S1 Normal       Code {s1:2d}: {rel(s1 - 7)}  (~{20 + s1 - 7} °C)')
print(f'S2 reduziert    Code {s2:2d}: {rel(s2 - 9)}  (~{14 + s2 - 9} °C)')
print(f'S3 Warmwasser   Code {s3:2d}: ' + ('0 (aus)' if s3 == 0 else f'{30 + 2 * s3} °C'))
print(f'S4 Programm     Code {s4:2d}: {PROG[s4]}')
print(f'S5 Neigung      Code {s5:2d}: {NEIG[s5]}')
print(f'S6 Niveau       Code {s6:2d}: {s6 * 3 - 12:+d}')
