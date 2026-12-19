#!/bin/sh
# Lese-API am PC prüfen
cd "$(dirname "$0")" && t=$(mktemp -d) || exit 1
trap 'rm -rf "$t"' EXIT
[ -f ../include/version.h ] || { mkdir "$t/i"; echo '#define FW_VERSION "test"' > "$t/i/version.h"; }
g++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Ifake -I../src -I../include -I"$t/i" test_api.cpp -o "$t/t" && "$t/t" > "$t/aus" && python3 -I - "$t/aus" <<'P'
import json, sys
a, n, c, d, s, v, z = [json.loads(l) for l in open(sys.argv[1], encoding="utf-8")]
assert all(v is None for k, v in a["temperaturen"].items() if k != "vorlauf") and set(a["relais"].values()) == {None}
assert n["temperaturen"] == {"aussen": -31.75, "kessel": 38.5, "warmwasser": 34.5, "mischer": None, "vorlauf": 31.5, "ruecklauf": None}, n
assert n["relais"] == {"brenner": True, "heizkreispumpe": True, "mischerkreispumpe": None, "speicherladepumpe": True, "zirkulationspumpe": False, "mischer_auf": None, "mischer_zu": None}
assert n["zeitprogramm"] == {"heizkreis": True, "mischerkreis": None, "warmwasser": False, "zirkulation": False}
assert n["einstellungen"] == {"raum_normal_k": 0, "raum_reduziert_k": 0, "warmwasser_ein": True, "warmwasser_soll": 42, "programm": "Normal/Abschalt", "neigung": 0.7, "niveau": 3}, n
assert n["stoerung"] == {"aktiv": False, "code": None} and n["meldungen_offen"] == 2 and n["bus_ok"] and n["zeit"]
assert c["einstellungen"]["warmwasser_soll"] == 62 and c["stoerung"] == {"aktiv": True, "code": "18"}
assert c["temperaturen"]["mischer"] == 40 and c["relais"]["mischerkreispumpe"] is True and c["relais"]["mischer_auf"] is False and c["zeitprogramm"]["mischerkreis"] is False   # mit Mischerkreis
assert d["temperaturen"]["kessel"] is None and d["relais"]["brenner"] is None and d["einstellungen"]["warmwasser_soll"] is None and d["einstellungen"]["warmwasser_ein"] is False
assert z["bus_ok"] is False and set(z["einstellungen"].values()) == {None} and z["zeit"] is None and z["stoerung"]["aktiv"] is None and set(z["zeitprogramm"].values()) == {None}
for x in (s, v): assert set(x["einstellungen"].values()) == {None} and set(x["zeitprogramm"].values()) == {None}, x   # Bus still bzw. Panel und Uhr veraltet
assert s["bus_ok"] is False and v["bus_ok"] is True
assert len({json.dumps([list(x), [list(v) for v in x.values() if isinstance(v, dict)]]) for x in (a, n, c, d, s, v, z)}) == 1   # immer dieselben Felder
print("API-Test ok")
P
