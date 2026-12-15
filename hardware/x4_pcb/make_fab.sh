#!/usr/bin/env bash
# Platine neu erzeugen, DRC prüfen, Gerber + Bohrdaten + Vorschau erzeugen und zippen
set -euo pipefail
cd "$(dirname "$0")"
NAME=$([ "${X4_VARIANT:-}" = pcba ] && echo x4board_pcba || echo x4board); export NAME
SUF=${NAME#x4board}; FAB=fab$SUF; export FAB SUF
[ "${SKIP_ROUTE:-0}" = 1 ] || ./drc.sh
python3 check_nets.py ${NAME}.kicad_pcb >/dev/null 2>&1 || { echo "Netzliste falsch - Abbruch" >&2; exit 1; }
python3 -c "import json,sys; d=json.load(open('drc$SUF.json')); sys.exit(1 if [x for x in d['violations'] if x['severity']=='error'] or d['unconnected_items'] else 0)" \
  || { echo "DRC nicht sauber - Abbruch" >&2; exit 1; }
rm -rf $FAB/gerber && mkdir -p $FAB/gerber
kicad-cli pcb export gerbers --layers F.Cu,B.Cu,F.Mask,B.Mask,F.Silkscreen,B.Silkscreen,Edge.Cuts \
  --subtract-soldermask -o $FAB/gerber/ ${NAME}.kicad_pcb >/dev/null
kicad-cli pcb export drill --format excellon --excellon-units mm --excellon-separate-th \
  -o $FAB/gerber/ ${NAME}.kicad_pcb >/dev/null
rm -f $FAB/x4board_gerber.zip
(cd $FAB/gerber && zip -q ../x4board_gerber.zip *)
R="kicad-cli pcb render --quality high --background opaque --width 2400 --height 2200 --zoom 0.9"
$R --side top    -o $FAB/render_oben.png  ${NAME}.kicad_pcb >/dev/null
$R --side bottom -o $FAB/render_unten.png ${NAME}.kicad_pcb >/dev/null
kicad-cli pcb render --quality high --background opaque --width 2400 --height 1800 --floor --perspective \
  --rotate "320,0,30" --zoom 0.8 -o $FAB/render_3d.png ${NAME}.kicad_pcb >/dev/null
# Bestückungsplan: nur Bestückungsdruck + Pads + Umriss (ohne Kupferfläche, sonst verschwindet die Schrift)
kicad-cli pcb export pdf --layers F.Silkscreen,F.Mask,Edge.Cuts --mode-single -o $FAB/bestueckung.pdf ${NAME}.kicad_pcb >/dev/null 2>&1 || true
# Draufsicht ohne 3D-Bauteile, damit die Beschriftung auf den Bauteilkörpern sichtbar ist
python3 - <<'PY'
import os, pcbnew
b = pcbnew.LoadBoard(os.environ["NAME"] + ".kicad_pcb")
for f in b.GetFootprints():
    f.Models().clear()
pcbnew.SaveBoard(os.environ["FAB"] + "/.x4board_ohne3d.kicad_pcb", b)
PY
$R --side top -o $FAB/render_beschriftung.png $FAB/.x4board_ohne3d.kicad_pcb >/dev/null
rm -f $FAB/.x4board_ohne3d.kicad_pcb $FAB/.x4board_ohne3d.kicad_prl $FAB/.x4board_ohne3d.kicad_pro
# Bestückungsdateien (PCBA-Variante): Stückliste + Positionen
if [ "$NAME" = x4board_pcba ]; then rm -rf $FAB/bestueckung; python3 gen_bom.py ${NAME}.kicad_pcb $FAB/bestueckung; fi
rm -f $FAB/x4board_paket.zip
zip -qj $FAB/x4board_paket.zip $FAB/x4board_gerber.zip $FAB/render_*.png $FAB/bestueckung.pdf README.md
echo; unzip -l $FAB/x4board_gerber.zip | tail -3; unzip -l $FAB/x4board_paket.zip | tail -3
