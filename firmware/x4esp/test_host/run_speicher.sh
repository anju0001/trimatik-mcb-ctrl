#!/bin/sh
# Aufgeschobenes Schreiben der Einstellungen am PC prüfen (nachgebildeter Bus)
cd "$(dirname "$0")" && t=$(mktemp -d) || exit 1
trap 'rm -rf "$t"' EXIT
g++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-pedantic -fsanitize=address,undefined -Ifake -I../src test_speicher.cpp -o "$t/t" && "$t/t"
