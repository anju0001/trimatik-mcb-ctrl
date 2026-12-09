#!/usr/bin/env bash
# Platzieren -> Freerouting -> Fertigstellen -> DRC (kompakt ausgegeben) -> Netzlistenprüfung
set -euo pipefail
cd "$(dirname "$0")"
NAME=$([ "${X4_VARIANT:-}" = pcba ] && echo x4board_pcba || echo x4board); export NAME
SUF=${NAME#x4board}; FAB=fab$SUF; export FAB SUF
FR=${FREEROUTING:-$HOME/.local/share/freerouting/freerouting-1.9.0.jar}
python3 gen_pcb.py place 2>&1 | grep -v assert
rm -f ${NAME}.ses
OPT=$([ "${FR_OPT:-0}" = 1 ] && echo "" || echo "-mt 0")
env -u DISPLAY xvfb-run -a java -jar "$FR" -de ${NAME}.dsn -do ${NAME}.ses -mp ${FR_PASSES:-2000} $OPT -da > freerouting$SUF.log 2>&1
[ -s ${NAME}.ses ] || { echo "Freerouting hat keine ${NAME}.ses erzeugt (siehe freerouting$SUF.log)" >&2; exit 1; }
python3 gen_pcb.py finish 2>&1 | grep -v assert
kicad-cli pcb drc --severity-all --format json -o drc$SUF.json ${NAME}.kicad_pcb >/dev/null
python3 - <<'PY'
import json, collections
import os; d=json.load(open('drc' + os.environ['SUF'] + '.json'))
v=d.get('violations',[]); u=d.get('unconnected_items',[])
err=[x for x in v if x['severity']=='error']
print('DRC: Fehler',len(err),'| Warnungen',len(v)-len(err),'| offen',len(u))
print(' Typen:', dict(collections.Counter((x['severity'][:4],x['type']) for x in v)))
for x in v:
    if x['type'] not in ('silk_overlap','silk_over_copper','silk_edge_clearance','text_height','text_thickness','lib_footprint_mismatch','lib_footprint_issues'):
        print(' ',x['severity'][:4],x['type'],'|',[(i['description'][:50],(round(i['pos']['x'],2),round(i['pos']['y'],2))) for i in x['items']])
for x in u[:40]:
    print('  UNCONN',[(i['description'][:50],(round(i['pos']['x'],2),round(i['pos']['y'],2))) for i in x['items']])
PY
python3 check_nets.py ${NAME}.kicad_pcb 2>&1 | grep -v assert
