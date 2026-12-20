"""Kleiner Broker, der streng prüft, was src/mqtt.cpp sendet. Aufruf über run_mqtt.sh."""
import json, queue, re, socket, subprocess, sys, threading, time

srv = socket.create_server(("127.0.0.1", 0))
PORT = srv.getsockname()[1]
art = "gut"      # gut | ablehnen | stumm (nimmt an, antwortet nie) | taub (Anmeldung ok, keine Ping-Antwort) | befehl (schickt ungefragt eine Nachricht)
ereignis = queue.Queue()
verb = None


def lies(c, n):
    b = b""
    while len(b) < n:
        x = c.recv(n - len(b))
        if not x: raise EOFError
        b += x
    return b


def bediene(c):
    modus = art
    def text(b, i):
        n = int.from_bytes(b[i:i + 2], "big")
        assert len(b) >= i + 2 + n
        return b[i + 2:i + 2 + n].decode(), i + 2 + n
    try:
        while True:
            kopf, n, f = lies(c, 1)[0], 0, 0
            while True:
                b = lies(c, 1)[0]
                n |= (b & 127) << f
                f += 7
                if b < 128: break
            d = lies(c, n)
            if kopf == 0x10:
                name, i = text(d, 0)
                assert (name, d[i]) == ("MQTT", 4)
                fl, keep = d[i + 1], int.from_bytes(d[i + 2:i + 4], "big")
                e = {"flags": fl, "keep": keep}
                i += 4
                for k in ["id", "willthema", "will"] + ["name"] * (fl >> 7) + ["pw"] * (fl >> 6 & 1): e[k], i = text(d, i)
                assert i == len(d)
                ereignis.put(("connect", e))
                if modus == "stumm": continue
                c.sendall(bytes([0x20, 2, 0, 5 if modus == "ablehnen" else 0]))
                if modus == "befehl": c.sendall(b"\x30\x20\x00\x0ctrimatik/set" + b"steuerung=1&s1=15 ")
            elif kopf >> 4 == 3:
                assert kopf & 14 == 0   # QoS 0
                t, i = text(d, 0)
                ereignis.put(("pub", t, d[i:].decode(), kopf & 1))
            elif kopf == 0xC0:
                ereignis.put(("ping",))
                if modus != "taub": c.sendall(b"\xd0\x00")
            elif kopf == 0xE0: ereignis.put(("ende",))
            else: ereignis.put(("FEHLER", kopf))
    except (EOFError, OSError): ereignis.put(("zu",))
    except Exception as x: ereignis.put(("FEHLER", repr(x)))


def annehmen():
    global verb
    while True:
        try: verb, _ = srv.accept()
        except OSError: return
        threading.Thread(target=bediene, args=(verb,), daemon=True).start()


threading.Thread(target=annehmen, daemon=True).start()
p = subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)


def b(*a):
    p.stdin.write("\t".join(map(str, a)) + "\n")
    p.stdin.flush()
    z = p.stdout.readline()
    assert z, "Testprogramm beendet"
    return z.strip()


def warte(f, s=5):   # bis f zutrifft; liefert alles bis dahin
    l, t = [], time.time() + s
    while time.time() < t:
        try: e = ereignis.get(timeout=0.05)
        except queue.Empty: continue
        assert e[0] != "FEHLER", e
        l.append(e)
        if f(e): return l
    raise AssertionError(("nicht gekommen", l[-5:], b("json")))


def stand(s, frist=5):
    t = time.time() + frist
    while True:
        j = json.loads(b("json"))
        if j["stand"] == s: return j
        assert time.time() < t, j
        time.sleep(0.02)


status = lambda e: e[0] == "pub" and e[1].endswith("/status")
ruhe = lambda s: (time.sleep(s), [ereignis.get() for _ in range(ereignis.qsize())])[1]

assert json.loads(b("json"))["stand"] == "aus" and not ruhe(0.3)   # ab Werk aus
for a, t in [((1, "", 1883, "", ""), "fehlt"), ((1, "mqtt://x", 1883, "", ""), "ohne mqtt"), ((1, "x" * 65, 1883, "", ""), "64"), ((1, "x", 0, "", ""), "Port"), ((1, "x", 1883, "", "geheim"), "Anmeldename")]:
    assert t in b("speichere", *a), (a, t)

assert b("speichere", 1, "127.0.0.1", PORT, "bo\"ard", "geheim123") == ""
l = warte(status)
c = l[0][1]
assert c == {"flags": 0xE6, "keep": 60, "id": "trimatik_a1b2c3", "willthema": "trimatik/a1b2c3/online", "will": "offline", "name": 'bo"ard', "pw": "geheim123"}, c
assert l[1] == ("pub", "trimatik/a1b2c3/online", "online", 1)
werte = json.loads(l[-1][2])
assert werte["temperaturen"]["kessel"] == 38.5 and l[-1][3] == 0
conf = {e[1]: json.loads(e[2]) for e in l[2:-1]}
assert all(e[3] == 1 for e in l[2:-1]) and len(conf) == len(l) - 3
assert len({x["unique_id"] for x in conf.values()}) == len(conf) and len({x["name"] for x in conf.values()}) == len(conf)
assert not any("mischer" in t for t in conf) and any("temperaturen_vorlauf" in t for t in conf) and not any("ruecklauf" in t for t in conf)
alle_felder = re.findall(r'"(\w+)":', l[-1][2])
for t, x in conf.items():   # jede Vorlage zeigt auf ein vorhandenes Feld, dessen Name nur einmal vorkommt (fehlt() verlässt sich darauf)
    assert re.fullmatch(r"homeassistant/(binary_)?sensor/trimatik_a1b2c3/\w+/config", t) and x["state_topic"] == "trimatik/a1b2c3/status" and x["availability_topic"] == "trimatik/a1b2c3/online"
    for pfad in re.findall(r"value_json\.([\w.]+)", x["value_template"]):
        v = werte
        for k in pfad.split("."): v = v[k]
for f in ("mischer", "vorlauf", "ruecklauf", "mischerkreispumpe", "mischer_auf", "mischer_zu", "mischerkreis"): assert alle_felder.count(f) == 1, f
j = stand("verbunden")
assert "geheim" not in json.dumps(j) and j["passwort_gesetzt"] and j["name"] == 'bo"ard'

# Takt 30 s (hier 3 s) samt Ping; Wechsel sofort; Mischer zählt nicht
t0 = time.time(); l = warte(status); assert 2.5 < time.time() - t0 < 3.5, time.time() - t0
t0 = time.time(); b("el", "25", "C4"); l = warte(status); assert time.time() - t0 < 0.5 and json.loads(l[-1][2])["relais"]["brenner"] is False
b("el", "25", "E4"); assert not [e for e in ruhe(0.5) if status(e)]
b("el", "32", "50"); l = warte(lambda e: status(e) and '"mischer":40.0' in e[2]); assert sum("mischer" in e[1] for e in l if e[0] == "pub") == 5   # Mischerkreis taucht auf: nachgemeldet
for i in range(90):   # häufige Wechsel über die Still-Frist (75 s) hinaus: Verbindung bleibt
    b("el", "25", "C5" if i % 2 else "C4"); time.sleep(0.1)
l = ruhe(0); assert ("zu",) not in l and l.count(("ping",)) >= 2 and sum(map(status, l)) > 60, l.count(("ping",))

# ESP steuert: sendet weiter und meldet den Wechsel sofort
for n in (1, 0):
    t0 = time.time(); b("level", n); l = warte(status); assert time.time() - t0 < 0.5 and json.loads(l[-1][2])["betrieb"]["esp_steuert"] is bool(n)
    l = ruhe(4); assert any(map(status, l)) and ("zu",) not in l
# Update: abmelden und schweigen
for an, aus in ((("update", 1), ("update", 0)),):
    b(*an); l = warte(lambda e: e == ("zu",)); assert l[-3:] == [("pub", "trimatik/a1b2c3/online", "offline", 1), ("ende",), ("zu",)], l[-3:]
    assert not ruhe(1)
    b(*aus); warte(status)
b("wlan", 0); warte(lambda e: e == ("zu",)); assert not ruhe(0.5); b("wlan", 1); warte(status)

# Passwort bleibt beim selben Broker, geht aber nie an einen anderen
assert "neu eingeben" in b("speichere", 1, "127.0.0.2", PORT, "board")
assert b("speichere", 1, "127.0.0.1", PORT, "board") == ""; assert [e for e in warte(status) if e[0] == "connect"][0][1]["pw"] == "geheim123"
n = json.loads(b("json"))["gesendet"]; assert b("speichere", 1, "127.0.0.1", PORT, "board") == "" and not [e for e in ruhe(0.5) if e[0] == "connect"]   # nichts geändert

# Ungefragte Nachricht vom Broker: ohne Wirkung, Verbindung bleibt
art = "befehl"; verb.shutdown(2); warte(status, 8); assert ("zu",) not in ruhe(1); stand("verbunden")
# Broker weg, dann wieder da; Wartezeit wächst
art = "ablehnen"; verb.shutdown(2); warte(lambda e: e[0] == "connect", 8); assert "Passwort" in stand("fehler")["fehler"]
l = [0.0, 0.0]
for i in range(2): t0 = time.time(); warte(lambda e: e[0] == "connect", 9); l[i] = time.time() - t0
assert l[1] > l[0] * 1.5, l
art = "stumm"; warte(lambda e: e[0] == "connect", 9); time.sleep(0.8); assert "gueltige Antwort" in stand("fehler")["fehler"]
art = "taub"; b("speichere", 0, "127.0.0.1", PORT, "board"); assert stand("aus"); ruhe(0.2); b("speichere", 1, "127.0.0.1", PORT, "board"); warte(status)
t0 = time.time(); warte(lambda e: e == ("zu",), 12); assert 6 < time.time() - t0 < 9 and "antwortet nicht mehr" in json.loads(b("json"))["fehler"]
srv.shutdown(2); srv.close()
for host, t in (("127.0.0.1", "lehnt die Verbindung ab"), ("8.8.8.8", "nicht im Heimnetz"), ("gibt-es-nicht.invalid", "nicht gefunden")):
    assert b("speichere", 1, host, PORT, "", "") == ""
    assert t in stand("fehler", 15)["fehler"], host
p.stdin.close()
assert p.wait(5) == 0
print("MQTT-Test ok")
