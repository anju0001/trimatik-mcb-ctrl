#!/usr/bin/env python3
"""Automatischer Hardware-Test X4-Board v2.3 (Gegenstück zu src/main.cpp).

  hwtest.py serve [--port /dev/ttyACM0]   hält den Port offen (im Hintergrund starten), Log in messungen/hwtest/
  hwtest.py cmd <befehl …>                 Rohbefehl an den ESP, Antwort als JSON
  hwtest.py check <schritt>                Prüfschritt ausführen und bewerten (Liste: hwtest.py check)
  hwtest.py stop                           Dienst beenden (z. B. vor dem Flashen)

Python aus PlatformIO nehmen (pyserial): ~/.platformio/penv/bin/python hwtest.py …
"""
import glob
import json
import os
import socket
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
LOGDIR = os.path.normpath(os.path.join(HERE, "..", "..", "messungen", "hwtest"))
SOCK = os.path.join(os.environ.get("XDG_RUNTIME_DIR", "/tmp"), "x4hwtest.sock")

ROWS = {11: 0, 16: 1, 17: 2, 22: 3}                      # Bit in "rows"
COLS = {26: 0, 25: 1, 24: 2, 23: 3, 12: 4, 13: 5, 14: 6, 15: 7}  # Bit in "cols"
KP = [(11, 26), (11, 25), (11, 24), (11, 23), (11, 12), (11, 13), (11, 14), (11, 15),
      (17, 26), (17, 25), (17, 24), (17, 23), (17, 12), (17, 13), (17, 14), (17, 15),
      (22, 26), (22, 25), (22, 24), (22, 23), (22, 12), (22, 13), (22, 14), (22, 15),
      (16, 13), (16, 14)]
KP_NAME = [f"S{s} Bit{b}" for s in (1, 4, 2, 5, 3, 6) for b in range(4)] + ["Pumpe HK A", "Pumpe HK B"]


# ---------------------------------------------------------------- Dienst
def serve(port=None):
    import serial
    if not port:
        cands = sorted(glob.glob("/dev/ttyACM*")) + sorted(glob.glob("/dev/ttyUSB*"))
        if not cands:
            sys.exit("kein serieller Port gefunden")
        port = cands[0]
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 0.05
    s.dtr = False   # Auto-Reset-Schaltung des DevKit nicht auslösen
    s.rts = False
    s.open()
    os.makedirs(LOGDIR, exist_ok=True)
    log = open(os.path.join(LOGDIR, time.strftime("hwtest_%Y%m%d_%H%M%S.log")), "a", buffering=1)
    if os.path.exists(SOCK):
        os.unlink(SOCK)
    srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    srv.bind(SOCK)
    srv.listen(1)
    srv.settimeout(0.1)
    boots = 0
    buf = b""
    print(f"Dienst an {port}, Socket {SOCK}", flush=True)

    def reopen():
        nonlocal s
        try:
            s.close()
        except Exception:
            pass
        log.write(f"{time.strftime('%H:%M:%S')} -- Port weg, warte auf {port}\n")
        while True:
            time.sleep(0.5)
            if os.path.exists(port):
                try:
                    s = serial.Serial()
                    s.port, s.baudrate, s.timeout = port, 115200, 0.05
                    s.dtr = False
                    s.rts = False
                    s.open()
                    log.write(f"{time.strftime('%H:%M:%S')} -- Port wieder da\n")
                    return
                except Exception:
                    pass

    def readline():
        nonlocal buf, boots
        while b"\n" not in buf:
            try:
                d = s.read(256)
            except Exception:
                reopen()
                return None
            if not d:
                return None
            buf += d
        ln, buf = buf.split(b"\n", 1)
        t = ln.decode("utf-8", "replace").rstrip("\r")
        log.write(f"{time.strftime('%H:%M:%S')} < {t}\n")
        if t.startswith('@{"boot"'):
            boots += 1
        return t

    while True:
        while readline() is not None:   # Rauschen/Boot-Log mitschreiben
            pass
        try:
            c, _ = srv.accept()
        except socket.timeout:
            continue
        with c:
            req = json.loads(c.recv(4096).decode())
            if req["cmd"] == "__stop__":
                c.sendall(b'{"stopped":1}')
                break
            b0 = boots
            log.write(f"{time.strftime('%H:%M:%S')} > {req['cmd']}\n")
            try:
                s.write((req["cmd"] + "\n").encode())
            except Exception:
                c.sendall(json.dumps({"error": "Port nicht verbunden"}).encode())
                reopen()
                continue
            t_end = time.time() + req.get("timeout", 60)
            ans = None
            while time.time() < t_end:
                t = readline()
                if t and t.startswith("@{") and not t.startswith('@{"boot"'):
                    ans = t[1:]
                    break
            if ans is None:
                ans = json.dumps({"error": "keine Antwort (Timeout)"})
            if boots != b0:
                d = json.loads(ans)
                d["WARN_RESET"] = boots - b0
                ans = json.dumps(d)
            c.sendall(ans.encode())
    srv.close()
    os.unlink(SOCK)


def cmd(line, timeout=60):
    c = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    try:
        c.connect(SOCK)
    except OSError:
        sys.exit("Dienst läuft nicht: hwtest.py serve im Hintergrund starten")
    c.sendall(json.dumps({"cmd": line, "timeout": timeout}).encode())
    data = b""
    while True:
        d = c.recv(65536)
        if not d:
            break
        data += d
    d = json.loads(data)
    if "error" in d:
        sys.exit(f"ESP: {d['error']}")
    if d.get("WARN_RESET"):
        print(f"!! ESP hat {d['WARN_RESET']}x neu gestartet (Brown-out? Reset-Grund: hwtest.py cmd info)")
    return d


# ---------------------------------------------------------------- Prüfschritte
fails = []


def ok(what, cond, detail=""):
    print(f"  [{' OK ' if cond else 'FEHL'}] {what}{('  (' + detail + ')') if detail else ''}")
    if not cond:
        fails.append(what)


def bits(v, names):
    return ",".join(str(k) for k, b in names.items() if v >> b & 1) or "-"


def ck_info():
    d = cmd("info")
    print(f"  {d}")
    ok("Flash 16 MB", d["flash"] == 16 * 1024 * 1024, str(d["flash"]))
    ok("PSRAM 8 MB (N16R8)", d["psram"] >= 8 * 1024 * 1024 - 65536, str(d["psram"]))


def ck_ruhe():
    cmd("safe")
    time.sleep(0.8)
    d = cmd("lv")
    print(f"  {d}")
    ok("IO48 = 1: J1-10 über K5a-NC an J2-10, Pull-up R8/D3", d["io48"] == 1)
    ok("IO47 = 1: J2-10 Pull-up", d["io47"] == 1)
    ok("Zeilen = 0 (nichts angeschlossen)", d["rows"] == 0, bits(d["rows"], ROWS))
    ok("Spalten = 0", d["cols"] == 0, bits(d["cols"], COLS))
    ok("LED-Leitungen = 0", d["led_gn"] == 0 and d["led_rt"] == 0)
    mv = d["mv"]
    print(f"  IO16 (J1-9 über K5b-NC, R77 100k + Teiler) = {mv['io16']} mV, erwartet ≈ 2300 (nur Info)")


def ck_rb():
    d = cmd("rb")
    ok(f"595-Kette: {d['n']} Muster über QH'/IO19 zurückgelesen", d["err"] == 0,
       f"{d['err']} falsch, erstes gesendet/zurück {d['first']}" if d["err"] else "")


def ck_k5():
    cmd("relay 1")
    time.sleep(0.3)
    d = cmd("lv")
    ok("Relais an: IO48 = 0 (J1-10 von J2-10 getrennt)", d["io48"] == 0)
    ok("Relais an: IO16 ≈ 0 V (J1-9 von J2-9 getrennt)", d["mv"]["io16"] < 400, f"{d['mv']['io16']} mV")
    ok("Relais an: IO47 = 1", d["io47"] == 1)
    ok("Rücklesen mit Kick fehlerfrei", d["rberr"] == 0, f"rberr {d['rberr']}")
    print("  -> Relais bleiben an (Klicken gehört? LED/Strom prüfen). Aus mit: check aus")


def ck_aus():
    cmd("safe")
    print("  Relais aus, Kick aus, Muster 0")


def ck_wd():
    d = cmd("wd")
    ok("Relais vor dem Test angezogen (IO48 = 0)", d["io48_on"] == 0)
    ok("Watchdog wirft Relais ab nach 250–900 ms", 250 <= d["drop_ms"] <= 900, f"{d['drop_ms']} ms, Soll ≈ 470")


def ck_sweep():
    d = cmd("sweep", 90)
    cmd("safe")
    print(f"  K5 hält bis {d['hold_min']} % PWM herunter, zieht ohne Anzugsimpuls ab {d['pull_min']} % an")
    ok("Hält sicher beim Standard 70 % (Halten bis ≤ 40 %)", 0 < d["hold_min"] <= 40, f"{d['hold_min']} %")
    ok("Zieht mit 100 % an", d["pull_min"] > 0, f"{d['pull_min']} %")


def ck_uart():
    d = cmd("uart")
    cmd("safe")
    ok("A: TX1 IO17 -> Q2 -> K5a -> J1-10 -> J2-10 -> RX2 IO47", d["a_ok"] == 1, f"empfangen {d['a_rx'] or '-'}")
    ok("A: Echo an IO48 (R79/R80)", d["a_echo"] > 10, f"{d['a_echo']} Flanken")
    ok("B: TX2 IO21 -> Q3 -> K5b -> J2-9 -> J1-9 -> RX1 IO16", d["b_ok"] == 1, f"empfangen {d['b_rx'] or '-'}")


def ck_mx():
    d = cmd("mx")
    cmd("safe")
    fed = [z for z, b in ROWS.items() if d["rows"] >> b & 1]
    print(f"  gespeiste Zeilen: {fed or 'keine'}")
    ok("mindestens eine Zeile gespeist", bool(fed))
    ok("alle Koppelpunkte aus -> Spalten 0", d["off"] == 0, bits(d["off"], COLS))
    ok("Relais aus (alle Bits gesetzt) -> Spalten 0 (K1–K4 trennen)", d["rel_off"] == 0, bits(d["rel_off"], COLS))
    exp_all = 0
    for i, (z, sp) in enumerate(KP):
        exp = 1 << COLS[sp] if z in fed else 0
        exp_all |= exp
        if z in fed:
            ok(f"Koppelpunkt {i:2} {KP_NAME[i]:11} Zeile {z} -> Spalte {sp}", d["kp"][i] == exp,
               f"gelesen {bits(d['kp'][i], COLS)}")
        elif d["kp"][i]:
            ok(f"Koppelpunkt {i:2} (Zeile {z} nicht gespeist) -> nichts", False, f"gelesen {bits(d['kp'][i], COLS)}")
    ok("alle Bits gesetzt -> Spalten der gespeisten Zeilen", d["all"] == exp_all, bits(d["all"], COLS))


def ck_lv():
    print(f"  {cmd('lv')}")


def ck_wifi():
    d = cmd("wifi", 30)
    for n, r in d["nets"]:
        print(f"  {r:4} dBm  {n}")
    ok("WLAN-Netze gefunden", d["n"] > 0, f"{d['n']}")


STEPS = {"info": ck_info, "ruhe": ck_ruhe, "rb": ck_rb, "k5": ck_k5, "aus": ck_aus, "wd": ck_wd, "sweep": ck_sweep,
         "uart": ck_uart, "mx": ck_mx, "lv": ck_lv, "wifi": ck_wifi}
AUTO = ["info", "ruhe", "rb", "k5", "aus", "wd", "sweep", "wifi"]


def main():
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    if a[0] == "serve":
        serve(a[2] if len(a) > 2 and a[1] == "--port" else None)
    elif a[0] == "stop":
        print(cmd("__stop__"))
    elif a[0] == "cmd":
        print(json.dumps(cmd(" ".join(a[1:])), ensure_ascii=False))
    elif a[0] == "check":
        names = a[1:] or []
        if not names:
            sys.exit("Schritte: " + " ".join(STEPS) + "  |  auto = " + " ".join(AUTO))
        if names == ["auto"]:
            names = AUTO
        for n in names:
            print(f"== {n}")
            STEPS[n]()
        print(f"== Ergebnis: {'alles OK' if not fails else str(len(fails)) + ' Fehler'}")
        sys.exit(1 if fails else 0)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
