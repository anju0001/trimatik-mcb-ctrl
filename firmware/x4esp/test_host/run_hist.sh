#!/bin/sh
# Verlauf-Archiv am PC prüfen (nachgebildeter Flash)
cd "$(dirname "$0")" && t=$(mktemp -d) || exit 1
trap 'rm -rf "$t"' EXIT
g++ -std=c++17 -O1 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -fsanitize=address,undefined -Ifake -I../src -I../include test_hist.cpp -o "$t/t" && "$t/t"
