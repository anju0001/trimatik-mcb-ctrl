#!/usr/bin/env python3
"""Baut die Web-UI zu EINER Seite zusammen (index.html + app.css + bedienfeld.svg/.js + app.js + bedienung.js) und schreibt sie gzip-gepackt
nach include/web_ui.h. Läuft automatisch vor jedem "pio run" (extra_scripts) oder von Hand:
  python3 web/build_web.py [--html datei]   (--html: ungepackte Seite zusätzlich ablegen, für den Nachbau web/mock_server.py)
"""
import gzip
import os
import subprocess
import sys

try:
    Import("env")  # noqa: F821 (PlatformIO)
    ROOT = env["PROJECT_DIR"]  # noqa: F821
    PIO = True
except NameError:
    ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    PIO = False


def read(name):
    with open(os.path.join(ROOT, "web", name), encoding="utf-8") as f:
        return f.read()


def page():
    html = read("index.html")
    for key, name in (("/*CSS*/", "app.css"), ("<!--SVG-->", "bedienfeld.svg"), ("/*BEDIENFELD*/", "bedienfeld.js"), ("/*APP*/", "app.js"), ("/*BEDIENUNG*/", "bedienung.js")):
        assert html.count(key) == 1, key
        html = html.replace(key, read(name))
    return html


def schreibe(name, text):   # nur bei Änderung schreiben, sonst übersetzt pio unnötig neu
    out = os.path.join(ROOT, "include", name)
    old = open(out, encoding="utf-8").read() if os.path.exists(out) else ""
    if text != old:
        with open(out, "w", encoding="utf-8") as f:
            f.write(text)


def version():
    """Nummer aus VERSION, dazu der Git-Stand: "1.0.0 (abc1234)", mit * bei nicht eingecheckten Änderungen an der Firmware"""
    nr = open(os.path.join(ROOT, "VERSION"), encoding="utf-8").read().strip()

    def git(*a):
        return subprocess.run(["git", "-C", ROOT, *a], capture_output=True, text=True, check=True).stdout.strip()
    try:
        stand = git("rev-parse", "--short=7", "HEAD") + ("*" if git("status", "--porcelain", "--", "src", "include", "web", "platformio.ini", "VERSION") else "")
    except (OSError, subprocess.CalledProcessError):
        return nr   # ohne Git gebaut
    return f"{nr} ({stand})"


def main():
    text = ("// Erzeugt von web/build_web.py - nicht bearbeiten\n#pragma once\n#include <stddef.h>\n#include <stdint.h>\n")
    for name, seite in (("WEB_UI", page()), ("WEB_SETUP", read("setup.html"))):   # setup.html: Seite im Einrichtungs-WLAN
        data = gzip.compress(seite.encode(), 9, mtime=0)
        text += f"static const size_t {name}_GZ_LEN = {len(data)};\nstatic const uint8_t {name}_GZ[] = {{{','.join(str(b) for b in data)}}};\n"
        print(f"{name}: {len(data)} Byte gepackt")
    schreibe("web_ui.h", text)
    v = version()
    schreibe("version.h", f'// Erzeugt von web/build_web.py - nicht bearbeiten\n#pragma once\n#define FW_VERSION "{v}"\n')
    print("Firmware-Version:", v)


main()
if not PIO and "--html" in sys.argv:
    with open(sys.argv[sys.argv.index("--html") + 1], "w", encoding="utf-8") as f:
        f.write(page())
