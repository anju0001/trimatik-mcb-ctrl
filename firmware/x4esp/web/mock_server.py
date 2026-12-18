#!/usr/bin/env python3
"""Nachbau der Web-Schnittstelle des X4-Boards zum Testen der Web-UI ohne Board (Regeln wie net.cpp/prog.cpp/control.cpp).
  python3 web/mock_server.py [port]     dann http://localhost:<port>/
Die Seite wird bei jedem Abruf frisch zusammengebaut. POST /mock mit JSON {"pfad.zum.feld": wert} ändert den Status;
"verlauf": false leert den Verlauf, "codierung": null löscht sie, "ausfall": true beantwortet alles außer /mock mit Abbruch."""
import copy, importlib.util, json, math, os, sys, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

spec = importlib.util.spec_from_file_location("build_web", os.path.join(os.path.dirname(os.path.abspath(__file__)), "build_web.py"))
bw = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bw)

ST0 = {"modus": "ESP aktiv", "steuerung": 1, "steuerung_text": "Vollsteuerung", "fehler": "", "meldungen_offen": 2, "meldung_fehler": True,
       "rtc": "keine", "relais": True, "halten": 70, "zeit": "Fr 14:05", "progmodus": "Erweitert",
       "panel": {"gueltig": True, "s": [7, 9, 0, 4, 8, 5], "pumpen": 0, "bursts": 73},
       "cpu_sieht": {"s": [7, 9, 10, 2, 9, 4], "pumpen": 0, "kanal": "DD", "kanal_quelle": "ESP-Programm", "hand_kanal": "00"},
       "esp_soll": {"s": [7, 9, 10, 2, 9, 4], "pumpen": 0}, "uhr": {"7F": "80", "45": "FF"},
       "cpu": {"25": "C5", "26": "CB", "2F": "00", "31": "EE", "32": "FF", "33": "8F", "35": "60", "37": "FF", "3A": "8F"},
       "led": {"gruen": 1, "rot": 0, "stoerung": False, "rot_blinkt": False},
       "bus": {"cpu_bytes": 9620, "uhr_bytes": 1360, "cpu_fehler": 0, "uhr_fehler": 0, "cpu_still_ms": 120, "antworten": 1200, "unbeantwortet": 0,
               "antwortzeit_us": {"anzahl": 1200, "min": -344, "mittel": -321, "max": -295, "ueber_600": 0, "ohne_flanke": 0}},
       "temperaturen": [{"rom": "28D8BEE50000005E", "rolle": "ruecklauf", "c": 48.25, "fehler": 0}, {"rom": "28F2A8E5000000C7", "rolle": "vorlauf", "c": 61.5, "fehler": 2}],
       "uptime_s": 98000, "rssi": -57}
S = {}


def reset():
    S.update(st=copy.deepcopy(ST0), verlauf=True, ausfall=False, sets=[],
             prog=[[["06:00-22:00"] for _ in range(7)] for _ in range(4)],
             meld=[{"id": 2, "zeit": "Fr 13:58", "ms": 99, "art": "Fehler", "quittiert": False, "anzahl": 3, "text": "Regelung meldet Fehler 58 (Sensor 5, Unterbrechung)."},
                   {"id": 1, "zeit": "--", "ms": 15606, "art": "Hinweis", "quittiert": False, "text": "ESP steuert jetzt: Vollsteuerung. <b>kein HTML</b>"}],
             cod={"aktuell": ["A8", "11", "60", "80"], "stand": 1797500000, "sicherung": ["A8", "11", "68", "80"], "gesichert": 1797000000}, pw=None, token=None, schreib=None, zurueck=None)
    S["prog"][0][3] = ["05:30-08:00", "16:00-23:00"]
    S["prog"][0][5] = ["22:00-06:00"]


def zeitraum(z):
    a, b = z.split("-")
    f = lambda t: int(t[:2]) * 60 + int(t[3:])
    return f(a), f(b)


def setze(q):
    st, err = S["st"], ""
    S["sets"].append(q)
    sw, ka = st["steuerung"] in (1, 3), st["steuerung"] in (1, 2)
    if "steuerung" in q:
        st["steuerung"] = int(q["steuerung"])
        st["modus"] = "ESP aktiv" if st["steuerung"] else "Bypass (mitlesen)"
    for r in ("vorlauf", "ruecklauf"):
        if r in q:
            for t in st["temperaturen"]:
                if t["rolle"] == r: t["rolle"] = ""
            for t in st["temperaturen"]:
                if q[r] and t["rom"] == q[r]: t["rolle"] = r
    for i in range(6):
        if f"s{i+1}" in q:
            if sw and i == 3 and int(q["s4"]) >= 6:
                if not S["token"] or q.get("token") != S["token"]:
                    err = "Diagnosestellungen nur im Expertenmodus"
                    continue
                if S["zurueck"] is None: S["zurueck"] = st["esp_soll"]["s"][3]
            elif i == 3: S["zurueck"] = None
            if sw: st["esp_soll"]["s"][i] = st["cpu_sieht"]["s"][i] = int(q[f"s{i+1}"])
            else: err = "Schalter werden nicht vom ESP gesteuert"
    if "pumpen" in q:
        if sw: st["esp_soll"]["pumpen"] = st["cpu_sieht"]["pumpen"] = int(q["pumpen"], 16) & 6
        else: err = "Schalter werden nicht vom ESP gesteuert"
    if "kanal_maske" in q:
        if ka:
            m, v = int(q["kanal_maske"], 16), int(q["kanal"], 16)
            st["cpu_sieht"]["hand_kanal"] = f"{m:02X}"
            st["cpu_sieht"]["kanal"] = f"{(0xFF & ~m) | (v & m):02X}"
        else: err = "Kanaele werden nicht vom ESP gesteuert"
    if q.get("frei") == "kanal": st["cpu_sieht"].update(hand_kanal="00", kanal="FF")
    if "prog" in q:
        z = [x for x in q["zeiten"].split(",") if x]
        orig = st["progmodus"] == "Original"
        if len(z) > (4 if orig else 10): err = "Hoechstens Zeitraeume je Tag"
        elif orig and len(q["tage"]) not in (1, 7): err = "Originalmodus: nur ein einzelner Tag oder die ganze Woche"
        elif orig and any(a > b for a, b in map(zeitraum, z)): err = "Originalmodus: AUS muss nach AN liegen"
        else:
            for d in q["tage"]: S["prog"][int(q["prog"])][int(d) - 1] = z
    if "progmodus" in q:
        if q["progmodus"] == "original" and any(a > b for k in S["prog"] for d in k for a, b in map(zeitraum, d)):
            err = "Diese Programme passen nicht ins Uhrmodell (max. 4 Zeitraeume, 0-24 Uhr): HK A Sa"
        else: st["progmodus"] = q["progmodus"].capitalize()
    return err


def codier_json():
    """Schreibvorgang im Zeitraffer: je 2 s oeffnen, lesen, uhr."""
    z, gel = "ruhe", 0
    if S["schreib"]:
        t0, neu = S["schreib"]
        n = int((time.time() - t0) / 2)
        z = ("oeffnen", "lesen", "uhr", "fertig")[min(n, 3)]
        gel = 2 if n == 1 else 4 * (n > 1)
        if n >= 2: S["cod"]["aktuell"] = neu
    return {**S["cod"], "passwort": S["pw"] is not None, "neu_ohne_altes": S["pw"] is None, "schreiben": z, "gelesen": gel, "fehler": "", "pruefung": 1 if z == "fertig" else 0}


def verlauf(woche):
    n, schritt = (672, 900) if woche else (720, 120)
    w = []
    for i in range(n if S["verlauf"] else 0):
        std = i * schritt / 3600
        k = 60 + 8 * math.sin(std * 2.2)
        zeile = [round(-2 + 5 * math.sin((std - 9) / 3.82), 1), round(k, 1), round(50 + 4 * math.cos(std), 1), None, round(k - 4, 1), round(k - 15, 1), int(50 + 50 * math.sin(std * 2.2 + 1))]
        w.append([None] * 7 if n // 2 < i < n // 2 + 20 else zeile)
    return {"schritt_s": schritt, "alter_s": 30, "reihen": ["aussen", "kessel", "speicher", "mischer", "vorlauf", "ruecklauf", "brenner"], "werte": w}


class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def out(self, body, typ="application/json", code=200, kopf=()):
        b = (body if isinstance(body, str) else json.dumps(body)).encode()
        self.send_response(code)
        self.send_header("Content-Type", typ + "; charset=utf-8")
        self.send_header("Content-Length", str(len(b)))
        for k, v in kopf: self.send_header(k, v)
        self.end_headers()
        self.wfile.write(b)

    def do_POST(self):
        roh = self.rfile.read(int(self.headers["Content-Length"])).decode()
        if self.path in ("/set", "/meldungen", "/codierung"): return self.befehl({k: v[0] for k, v in parse_qs(roh, keep_blank_values=True).items()}, self.path)
        if self.path in ("/experte", "/codieren"):
            q = {k: v[0] for k, v in parse_qs(roh, keep_blank_values=True).items()}
            if self.path == "/experte":
                if "neu" in q:
                    if len(q["neu"]) < 8: return self.out("Das Passwort braucht 8 bis 64 Zeichen", "text/plain", 403)
                    if S["pw"] is not None and q["alt"] != S["pw"]: return self.out("Passwort falsch", "text/plain", 403)
                    S["pw"] = q["neu"]
                elif "ende" in q:
                    S["token"] = None
                    if S["zurueck"] is not None: S["st"]["esp_soll"]["s"][3] = S["st"]["cpu_sieht"]["s"][3] = S["zurueck"]
                    S["zurueck"] = None
                elif q.get("passwort") != S["pw"] or S["pw"] is None: return self.out("Passwort falsch", "text/plain", 403)
                else: S["token"] = "t%d" % time.time_ns()
                return self.out({"token": S["token"] or "", "gueltig_s": 600})
            if not S["token"] or q["token"] != S["token"]: return self.out("Expertenmodus abgelaufen, bitte neu anmelden", "text/plain", 409)
            if S["st"]["modus"] != "ESP aktiv": return self.out("Geht nur, wenn der ESP steuert (Einstellungen)", "text/plain", 409)
            S["schreib"] = (time.time(), [q["werte"][i:i + 2] for i in range(0, 8, 2)])
            return self.out(codier_json())
        d = json.loads(roh)
        if d.pop("reset", None): reset()
        for k, v in d.items():
            if k in ("verlauf", "ausfall"): S[k] = v
            elif k == "codierung": S["schreib"] = None; S["cod"] = {"aktuell": v, "stand": 0, "sicherung": None, "gesichert": 0}
            else:
                *p, last = k.split(".")
                o = S["st"]
                for x in p: o = o[x]
                o[last] = v
        self.out({"sets": S["sets"]})

    def befehl(self, q, pfad):
        if pfad == "/set":
            e = setze(q)
            return self.out(e, "text/plain", 409) if e else self.out(S["st"])
        if pfad == "/codierung":
            if "sichern" in q:
                if not S["cod"]["aktuell"]: return self.out("Codierung noch nicht vollständig empfangen", "text/plain", 409)
                S["cod"].update(sicherung=list(S["cod"]["aktuell"]), gesichert=int(time.time()))
            return self.out(codier_json())
        if pfad == "/meldungen":
            if "loeschen" in q: S["meld"] = [m for m in S["meld"] if not (m["quittiert"] and q["loeschen"] in ("0", str(m["id"])))]
            if "quittieren" in q:
                for m in S["meld"]:
                    if q["quittieren"] in ("0", str(m["id"])): m["quittiert"] = True
                offen = [m for m in S["meld"] if not m["quittiert"]]
                S["st"].update(meldungen_offen=len(offen), meldung_fehler=any(m["art"] == "Fehler" for m in offen))
            return self.out(S["meld"])

    def do_GET(self):
        u = urlsplit(self.path)
        q = {k: v[0] for k, v in parse_qs(u.query, keep_blank_values=True).items()}
        if S["ausfall"]:
            self.close_connection = True
            return
        if u.path == "/": return self.out(bw.page(), "text/html")
        if u.path == "/status.json": return self.out(S["st"])
        if u.path == "/set" or {"quittieren", "loeschen", "sichern"} & set(q): return self.out("Nur per POST", "text/plain", 405)
        if u.path in ("/meldungen", "/codierung"): return self.befehl({}, u.path)
        if u.path == "/lernen":
            return self.out({"progmodus": S["st"]["progmodus"], "vollstaendig": False, "tage": [{"bekannt": d < 3, "unklar": d == 4, "abweichend": d == 1, "bestaetigt": 1} for d in range(7)],
                             "gelernt": [[[]] * 7] * 4, "esp": S["prog"]})
        if u.path == "/verlauf": return self.out(verlauf(q.get("bereich") == "7d"))
        if u.path == "/log":
            seit, top = int(q.get("seit", 0)), 200
            return self.out("".join(f"{i}.020 B 1F {'25 D0' if i % 5 == 0 else '33 8F'}\n" for i in range(seit + 1, top + 1)), "text/plain", kopf=[("X-Log-Last", str(top))])
        self.out("?", "text/plain", 404)


if __name__ == "__main__":
    reset()
    srv = ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1]) if len(sys.argv) > 1 else 8080), H)
    print("bereit http://localhost:%d/" % srv.server_port, flush=True)
    srv.serve_forever()
