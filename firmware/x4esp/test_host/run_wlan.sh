#!/bin/sh
# Abläufe des WLAN-Teils am PC prüfen (nachgebildeter Funk, mit Speicherprüfung)
cd "$(dirname "$0")" && t=$(mktemp -d) && g++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined -Ifake -I../src test_wlan.cpp -o "$t/t" && "$t/t"
r=$?; rm -rf "$t"; exit $r
