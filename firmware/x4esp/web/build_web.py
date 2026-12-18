#!/usr/bin/env python3
"""Baut die Web-UI zu EINER Seite zusammen (index.html + app.css + bedienfeld.svg/.js + app.js + bedienung.js) und schreibt sie gzip-gepackt
nach include/web_ui.h. Läuft automatisch vor jedem "pio run" (extra_scripts) oder von Hand:
  python3 web/build_web.py [--html datei]   (--html: ungepackte Seite zusätzlich ablegen, für den Nachbau web/mock_server.py)
"""
import gzip
import os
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


def main():
    data = gzip.compress(page().encode(), 9, mtime=0)
    body = ",".join(str(b) for b in data)
    text = ("// Erzeugt von web/build_web.py - nicht bearbeiten\n#pragma once\n#include <stddef.h>\n#include <stdint.h>\n"
            f"static const size_t WEB_UI_GZ_LEN = {len(data)};\nstatic const uint8_t WEB_UI_GZ[] = {{{body}}};\n")
    out = os.path.join(ROOT, "include", "web_ui.h")
    old = open(out).read() if os.path.exists(out) else ""
    if text != old:   # nur bei Änderung schreiben, sonst übersetzt pio unnötig neu
        with open(out, "w") as f:
            f.write(text)
    print(f"Web-UI: {len(data)} Byte gepackt")


main()
if not PIO and "--html" in sys.argv:
    with open(sys.argv[sys.argv.index("--html") + 1], "w", encoding="utf-8") as f:
        f.write(page())
