#!/usr/bin/env python3
"""Update-Dateien für die Webseite des Boards signieren (Aufbau: src/update_kopf.h).
  tools/signiere.py schluessel <datei.pem>        neuen privaten Schlüssel anlegen (nie veröffentlichen, Sicherung aufbewahren!)
  tools/signiere.py oeffentlich <a.pem> <b.pem>   src/update_key.h erzeugen: beide Schlüssel gelten, b ist der Ersatz
  tools/signiere.py datei <firmware.bin> <ziel.x4fw> --schluessel <a.pem> [--privat]
Ohne --privat geht nur ein Release-Build (Kennung in der Datei), und auch der nur ohne Zugangsdaten aus include/secrets.h und ohne Pfade dieses PCs."""
import argparse, hashlib, os, re, struct, sys
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAGIC, KOPF, MAX = b"X4FW\0\0\0\1", 256, 0x640000


def lade(pfad):
    return serialization.load_pem_private_key(open(pfad, "rb").read(), None)


def oeffentlich(k):
    return k.public_key().public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo)


def geheimnisse():
    p = os.path.join(ROOT, "include", "secrets.h")
    if not os.path.exists(p): return []
    return [(n, w.replace('\\"', '"').replace("\\\\", "\\").encode()) for n, w in re.findall(r'^\s*#\s*define\s+(\w+)\s+"((?:[^"\\]|\\.)+)"', open(p, encoding="utf-8").read(), re.M)]


def packe(bild, schluessel):
    m = re.search(rb"X4FWVERSION=([ -~]{1,47})\0", bild)
    if not m: raise SystemExit("Keine Versionskennung in der Firmware gefunden")
    if bild[:1] != b"\xe9" or len(bild) > MAX: raise SystemExit("Das ist kein passendes Firmware-Abbild")
    kopf = MAGIC + struct.pack("<I", len(bild)) + m[1].ljust(48, b"\0") + hashlib.sha256(bild).digest()
    sig = schluessel.sign(kopf, ec.ECDSA(hashes.SHA256()))
    return (kopf + bytes([len(sig)]) + sig).ljust(KOPF, b"\0") + bild, m[1].decode()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest="was", required=True)
    s.add_parser("schluessel").add_argument("pfad")
    o = s.add_parser("oeffentlich"); o.add_argument("a"); o.add_argument("b")
    d = s.add_parser("datei"); d.add_argument("bild"); d.add_argument("ziel"); d.add_argument("--schluessel", required=True); d.add_argument("--privat", action="store_true")
    a = p.parse_args()
    if a.was == "schluessel":
        pem = ec.generate_private_key(ec.SECP256R1()).private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption())
        with os.fdopen(os.open(a.pfad, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as f: f.write(pem)   # überschreibt nie
        print("angelegt:", a.pfad)
    elif a.was == "oeffentlich":
        t = "// Erzeugt von tools/signiere.py: öffentliche Schlüssel für Update-Dateien (A im Gebrauch, B Ersatz)\n#pragma once\n#include <stdint.h>\n"
        for n, pf in (("A", a.a), ("B", a.b)):
            k = oeffentlich(lade(pf)); assert len(k) == 91
            t += f"static const uint8_t UPDATE_KEY_{n}[91] = {{{', '.join(map(str, k))}}};\n"
        open(os.path.join(ROOT, "src", "update_key.h"), "w", encoding="utf-8").write(t)
    else:
        bild = open(a.bild, "rb").read()
        drin = [n for n, w in geheimnisse() if w in bild]
        if not a.privat and b"X4FWART=release\0" not in bild: raise SystemExit("Abgelehnt: kein Release-Build" + (f", enthält Zugangsdaten ({', '.join(drin)})" if drin else "") + ". Mit 'pio run -e release' bauen, oder --privat nur für das eigene Board.")
        if not a.privat and os.path.expanduser("~").encode() in bild: raise SystemExit("Abgelehnt: enthält Pfade dieses PCs (Home-Ordner)")
        if drin and not a.privat: raise SystemExit(f"Abgelehnt: enthält Zugangsdaten ({', '.join(drin)}). Mit 'pio run -e release' bauen, oder --privat nur für das eigene Board.")
        aus, v = packe(bild, lade(a.schluessel))
        open(a.ziel, "wb").write(aus)
        print(f"{a.ziel}: {v}, {len(aus)} Byte" + (", ENTHÄLT ZUGANGSDATEN, nicht weitergeben" if drin else ""))


if __name__ == "__main__": main()
