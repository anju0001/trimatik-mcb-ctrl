#!/usr/bin/env python3
"""Nachbau der Web-Schnittstelle des X4-Boards zum Testen der Web-UI ohne Board (Regeln wie net.cpp/prog.cpp/control.cpp).
  python3 web/mock_server.py [port]     dann http://localhost:<port>/
Die Seite wird bei jedem Abruf frisch zusammengebaut. POST /mock mit JSON {"pfad.zum.feld": wert} ändert den Status;
"verlauf": false leert den Verlauf, "codierung": null löscht sie, "ausfall": true beantwortet alles außer /mock mit Abbruch."""
import binascii, copy, importlib.util, json, math, os, sys, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

spec = importlib.util.spec_from_file_location("build_web", os.path.join(os.path.dirname(os.path.abspath(__file__)), "build_web.py"))
bw = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bw)

ST0 = {"modus": "ESP aktiv", "steuerung": 1, "steuerung_text": "Vollsteuerung", "fehler": "", "meldungen_offen": 2, "meldung_fehler": True,
       "rtc": "keine", "rtc_info": {"zeit": 1797600000, "abweichung_ms": -340, "gemessen": 1797598800, "batterie": "ungeprueft", "batterie_zeit": 0}, "relais": True, "halten": 70, "zeit": "Fr 14:05", "progmodus": "Erweitert",
       "panel": {"gueltig": True, "s": [7, 9, 0, 4, 8, 5], "pumpen": 0, "bursts": 73},
       "cpu_sieht": {"s": [7, 9, 10, 2, 9, 4], "pumpen": 0, "kanal": "DD", "kanal_quelle": "ESP-Programm", "hand_kanal": "00", "hand_wert": "00"},
       "warmwasser_jetzt": {"aktiv": False, "code": 10},
       "esp_soll": {"s": [7, 9, 10, 2, 9, 4], "zeit": [None] * 6, "pumpen": 0}, "uhr": {"7F": "80", "45": "FF"},
       "cpu": {"25": "C5", "26": "CB", "2F": "00", "31": "EE", "32": "FF", "33": "8F", "35": "60", "37": "FF", "3A": "8F"},
       "led": {"gruen": 1, "rot": 0, "stoerung": False, "rot_blinkt": False},
       "bus": {"cpu_bytes": 9620, "uhr_bytes": 1360, "cpu_fehler": 0, "uhr_fehler": 0, "cpu_still_ms": 120, "antworten": 1200, "unbeantwortet": 0,
               "antwortzeit_us": {"anzahl": 1200, "min": -344, "mittel": -321, "max": -295, "ueber_600": 0, "ohne_flanke": 0}},
       "temperaturen": [{"rom": "28D8BEE50000005E", "rolle": "ruecklauf", "c": 48.25, "fehler": 0}, {"rom": "28F2A8E5000000C7", "rolle": "vorlauf", "c": 61.5, "fehler": 2}],
       "system": {"version": "1.0.0 (abc1234)", "build": "12ab34cd", "update": "freigegeben"}, "uptime_s": 98000, "rssi": -57}
S = {}


def reset():
    S.update(st=copy.deepcopy(ST0), verlauf=True, ausfall=False, sets=[], ww=None,
             sonder=[], prog=[[["06:00-22:00"] for _ in range(7)] for _ in range(4)],
             meld=[{"id": 2, "zeit": "Fr 13:58", "ms": 99, "art": "Fehler", "quittiert": False, "anzahl": 3, "text": "Regelung meldet Fehler 58 (Sensor 5, Unterbrechung)."},
                   {"id": 1, "zeit": "--", "ms": 15606, "art": "Hinweis", "quittiert": False, "text": "ESP steuert jetzt: Vollsteuerung. <b>kein HTML</b>"}],
             cod={"aktuell": ["A8", "11", "60", "80"], "stand": 1797500000, "sicherung": ["A8", "11", "68", "80"], "gesichert": 1797000000}, pw=None, token=None, schreib=None, zurueck=None,
             wlan={"verbunden": "Heimnetz", "ip": "192.168.1.50", "rssi": -90, "netze": ["Heimnetz", "Keller <b>"], "gefunden": None}, probe=None, suche=0, ap=False, up={"stand": "leer", "version": "", "groesse": 0, "empfangen": 0, "geschrieben": 0, "fehler": "", "probe": False, "probe_rest_s": 0}, updat=b"", upt=0, stoer=0)
    S["mqtt"] = {"an": False, "host": "", "port": 1883, "name": "", "passwort_gesetzt": False}
    S["mqtt_t"] = 0
    S["prog"][0][3] = ["05:30-08:00", "16:00-23:00"]
    S["prog"][0][5] = ["22:00-06:00"]


def zeitraum(z):
    a, b = z.split("-")
    f = lambda t: int(t[:2]) * 60 + int(t[3:])
    return f(a), f(b)


def fenster(e):
    """Minuten der Woche, in denen eine Abweichung gilt (wie zeitplan.h)"""
    a, b = zeitraum(e.split(",")[4])
    return {((int(d) - 1) * 1440 + a + m) % 10080 for d in e.split(",")[3] for m in range((b - a) % 1440 or 1440)}


def abweichung():
    st = S["st"]
    tag, _, zeit = st["zeit"].partition(" ")
    jetzt = ["Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"].index(tag) * 1440 + int(zeit[:2]) * 60 + int(zeit[3:]) if zeit else -1
    neu = [None] * 6
    for e in S["sonder"]:
        if e[0] == "1" and jetzt in fenster(e): neu[int(e[2]) - 1] = int(e.split(",")[2])
    aktiv = st["steuerung"] in (1, 3) and st["modus"] == "ESP aktiv"
    for i in range(3):
        if aktiv and (neu[i] is not None or st["esp_soll"]["zeit"][i] is not None): st["cpu_sieht"]["s"][i] = st["esp_soll"]["s"][i] if neu[i] is None else neu[i]
    st["esp_soll"]["zeit"] = neu
    return st


def ww_code():
    e = S["st"]["esp_soll"]
    return e["zeit"][2] or e["s"][2] if S["st"]["steuerung"] in (1, 3) else S["st"]["panel"]["s"][2]


def ww_ende():
    if S["ww"]: S["st"]["cpu_sieht"]["s"][3], S["st"]["cpu_sieht"]["kanal"] = S["ww"]
    S["ww"] = None


def warmwasser():
    """Wie wwjetzt.h, ohne den Anstoß"""
    st = abweichung()
    if S["ww"] and (st["modus"] != "ESP aktiv" or not ww_code()): ww_ende()
    if S["ww"]:
        st["cpu_sieht"]["s"][3] = 5
        st["cpu_sieht"]["kanal"] = f"{int(st['cpu_sieht']['kanal'], 16) & 0xCC | 0x44:02X}"
    st["warmwasser_jetzt"] = {"aktiv": bool(S["ww"]), "code": ww_code()}
    return st


def setze(q):
    st, err = S["st"], ""
    S["sets"].append(q)
    sw, ka = st["steuerung"] in (1, 3), st["steuerung"] in (1, 2)
    if "steuerung" in q:
        neu = int(q["steuerung"])
        if neu in (1, 3) and not sw and st["panel"]["gueltig"] and st["panel"]["s"][3] < 6:   # wie uebernahme.h
            st["esp_soll"].update(s=list(st["panel"]["s"]), pumpen=st["panel"]["pumpen"])
        st["steuerung"] = neu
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
            if m & ~v & 0x44 and not int(st["cpu_sieht"]["hand_kanal"], 16) & ~int(st["cpu_sieht"]["hand_wert"], 16) & 0x44: ww_ende()
            st["cpu_sieht"].update(hand_kanal=f"{m:02X}", hand_wert=f"{v & m:02X}")
            st["cpu_sieht"]["kanal"] = f"{(0xFF & ~m) | (v & m):02X}"
        else: err = "Kanaele werden nicht vom ESP gesteuert"
    if q.get("frei") == "kanal": st["cpu_sieht"].update(hand_kanal="00", hand_wert="00", kanal="FF")
    if "warmwasser" in q:
        if q["warmwasser"] == "aus": ww_ende()
        elif st["modus"] != "ESP aktiv": err = "Geht nur, wenn der ESP steuert (Einstellungen)"
        elif not ww_code(): err = "Warmwasser (S3) steht auf aus"
        elif not S["ww"]: S["ww"] = (st["cpu_sieht"]["s"][3], st["cpu_sieht"]["kanal"])
    if q.get("lernen") == "uebernehmen": S["folgt"] = True
    if "prog" in q:
        S["folgt"] = False
        z = [x for x in q["zeiten"].split(",") if x]
        orig = st["progmodus"] == "Original"
        if len(z) > (4 if orig else 10): err = "Hoechstens Zeitraeume je Tag"
        elif orig and len(q["tage"]) not in (1, 7): err = "Originalmodus: nur ein einzelner Tag oder die ganze Woche"
        elif orig and any(a > b for a, b in map(zeitraum, z)): err = "Originalmodus: AUS muss nach AN liegen"
        else:
            for d in q["tage"]: S["prog"][int(q["prog"])][int(d) - 1] = z
    if "sonder" in q:
        l = [x for x in q["sonder"].split(";") if x]
        an = [x for x in l if x[0] == "1"]
        if len(l) > 8: err = "Hoechstens 8 Abweichungen"
        elif any(a[2] == b[2] and fenster(a) & fenster(b) for i, a in enumerate(an) for b in an[:i]): err = "Zwei Abweichungen fuer denselben Einstellwert ueberschneiden sich"
        else: S["sonder"] = l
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
    return {"schritt_s": schritt, "alter_s": 30, "reihen": ["aussen", "kessel", "speicher", "mischer", "vorlauf", "ruecklauf", "brenner"], "archiv": 12 if S["verlauf"] else 0, "werte": w}


def archiv(ab, n):
    """12 Sektoren, der letzte halb voll; eine Zeile beschädigt. Aufbau wie packe() in hist.cpp"""
    ende, gesamt, b = int(time.time()), 11 * 256 + 128, b""
    for i in range(ab * 256, (ab + n) * 256):
        if i >= gesamt:
            b += b"\xff" * 16
            continue
        v = [x & 0xFFF for x in (-52, 605, 500, -2048, 570, 450)]
        z = (ende - (gesamt - 1 - i) * 120).to_bytes(4, "little") + b"".join((v[k] << 12 | v[k + 1]).to_bytes(3, "big") for k in (0, 2, 4)) + bytes([100 if i % 2 else 255])
        z += binascii.crc_hqx(z, 0xFFFF).to_bytes(2, "big")
        b += b"\x00" * 16 if i == gesamt - 5 else z
    return b


def wlan_json():
    w, p = S["wlan"], S["probe"]
    stand, fehler = "keine", ""
    if p:
        stand = "laeuft" if time.time() - p[0] < 1.5 else "fehler" if p[2] == "falschfalsch" else "ok"
        if stand == "fehler": fehler = "Anmeldung abgelehnt, vermutlich falsches Passwort (Grund 15)"
        if stand == "ok": w.update(verbunden=p[1], ip="192.168.2.77", rssi=-55, netze=([p[1]] + [n for n in w["netze"] if n != p[1]])[:4])
    sucht = time.time() - S["suche"] < 1
    if S["suche"] and not sucht: w["gefunden"] = [{"ssid": "Werkstatt", "rssi": -52, "offen": False}, {"ssid": "Heimnetz", "rssi": -90, "offen": False}]
    return {**w, "probe": {"stand": stand, "ssid": p[1] if p else "", "fehler": fehler}, "sucht": sucht, "ap": {"offen": S["ap"], "name": "Trimatik-Einrichtung"}}


def mqtt_json():
    m = S["mqtt"]
    stand = "aus" if not m["an"] else "verbindet" if time.time() - S["mqtt_t"] < 1 else "fehler" if m["host"] == "falsch" else "verbunden"
    return {**m, "stand": stand, "fehler": "Broker nicht gefunden (Name oder Adresse pruefen)" if stand == "fehler" else "", "thema": "trimatik/a1b2c3", "gesendet": 7, "stapel_frei": 2000}


def update_json():
    u = S["up"]
    if u["stand"] == "schreibt":
        u["geschrieben"] = int(min(1, (time.time() - S["upt"]) / 1) * u["groesse"])
        if time.time() - S["upt"] > 1.2:
            S["st"]["system"].update(version=u["version"], build="99999999", update="auf Probe")
            u.update(stand="leer", version="", probe=True, probe_rest_s=700)
    return {**u, "laufend": S["st"]["system"]["version"]}


class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def out(self, body, typ="application/json", code=200, kopf=()):
        b = body if isinstance(body, bytes) else (body if isinstance(body, str) else json.dumps(body)).encode()
        self.send_response(code)
        self.send_header("Content-Type", typ + "; charset=utf-8")
        self.send_header("Content-Length", str(len(b)))
        for k, v in kopf: self.send_header(k, v)
        self.end_headers()
        self.wfile.write(b)

    def do_POST(self):
        roh = self.rfile.read(int(self.headers["Content-Length"]))
        if self.path == "/update_teil":
            u, ab = S["up"], int(self.headers["X-Offset"])
            if not S["token"] or self.headers["X-Token"] != S["token"]: return self.out("Expertenmodus abgelaufen, bitte neu anmelden", "text/plain", 409)
            if ab == 0:
                if roh[92] == 0: return self.out("Die Signatur stimmt nicht: Datei beschaedigt oder nicht vom Hersteller", "text/plain", 409)
                S["updat"] = roh
                u.update(stand="empfang", version=roh[12:60].rstrip(b"\0").decode(), groesse=256 + int.from_bytes(roh[8:12], "little"), empfangen=256, fehler="")
            elif ab == u["empfangen"]:
                S["stoer"] += 1
                if S["stoer"] == 2:   # Abbruch mitten im Stück: nichts übernommen
                    self.close_connection = True
                    return
                S["updat"] += roh
                u["empfangen"] += len(roh)
                if S["stoer"] == 3:   # übernommen, aber die Antwort geht verloren
                    self.close_connection = True
                    return
                if u["empfangen"] == u["groesse"]: u["stand"] = "bereit"
            return self.out(update_json())
        roh = roh.decode()
        if self.path in ("/set", "/meldungen", "/codierung", "/wlan", "/mqtt", "/update"): return self.befehl({k: v[0] for k, v in parse_qs(roh, keep_blank_values=True).items()}, self.path)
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
            return self.out(e, "text/plain", 409) if e else self.out(warmwasser())
        if pfad == "/codierung":
            if "sichern" in q:
                if not S["cod"]["aktuell"]: return self.out("Codierung noch nicht vollständig empfangen", "text/plain", 409)
                S["cod"].update(sicherung=list(S["cod"]["aktuell"]), gesichert=int(time.time()))
            return self.out(codier_json())
        if pfad == "/update":
            if "aktion" in q:
                if not S["token"] or q["token"] != S["token"]: return self.out("Expertenmodus abgelaufen, bitte neu anmelden", "text/plain", 409)
                if q["aktion"] == "installieren": S["up"]["stand"], S["upt"] = "schreibt", time.time()
                else: S["up"].update(stand="leer", version="", fehler="")
            return self.out(update_json())
        if pfad == "/wlan":
            a = q.get("aktion")
            if a == "suchen": S["suche"] = time.time()
            elif a == "ap": S["ap"] = True
            elif a == "loeschen": S["wlan"]["netze"].remove(q["ssid"])
            elif a in ("verbinden", "wechseln"):
                if a == "verbinden" and (not q["ssid"] or 0 < len(q["passwort"]) < 8): return self.out("WLAN-Passwort: 8 bis 63 Zeichen, leer nur bei offenen Netzen", "text/plain", 409)
                S["probe"] = (time.time(), q["ssid"], q.get("passwort", ""))
            return self.out(wlan_json())
        if pfad == "/mqtt":
            m = S["mqtt"]
            if q:
                if q["an"] == "1" and not q["host"]: return self.out("Adresse des Brokers fehlt", "text/plain", 409)
                if "passwort" not in q and m["passwort_gesetzt"] and (q["host"], int(q["port"])) != (m["host"], m["port"]): return self.out("Anderer Broker: bitte das Passwort neu eingeben", "text/plain", 409)
                S["mqtt"] = {"an": q["an"] == "1", "host": q["host"], "port": int(q["port"]), "name": q["name"], "passwort_gesetzt": bool(q["passwort"]) if "passwort" in q else m["passwort_gesetzt"]}
                S["mqtt_t"] = time.time()
            return self.out(mqtt_json())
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
        if u.path == "/status.json": return self.out(warmwasser())
        if u.path == "/set" or {"quittieren", "loeschen", "sichern"} & set(q): return self.out("Nur per POST", "text/plain", 405)
        if u.path == "/setup": return self.out(bw.read("setup.html"), "text/html")
        if u.path in ("/meldungen", "/codierung", "/wlan", "/mqtt", "/update"): return self.befehl({}, u.path)
        if u.path == "/lernen":
            return self.out({"progmodus": S["st"]["progmodus"], "folgt": S.get("folgt", True), "vollstaendig": False, "tage": [{"bekannt": d < 3, "unklar": d == 4, "abweichend": d == 1, "bestaetigt": 1, "gesehen": 100 if d < 3 else 0} for d in range(7)],
                             "gelernt": [[[]] * 7] * 4, "beobachtet": [[[]] * 7] * 4, "esp": S["prog"], "sonder": S["sonder"]})
        if u.path == "/verlauf_roh":
            S["roh"] = S.get("roh", 0) + 1
            if S["roh"] == 2:   # eine Störung: Die Seite muss es wiederholen
                self.close_connection = True
                return
            return self.out(archiv(int(q["ab"]), int(q["n"])), "application/octet-stream")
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
