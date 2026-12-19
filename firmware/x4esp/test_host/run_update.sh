#!/bin/sh
# Update-Dateien am PC prüfen: echte Signaturen, echte mbedTLS, nachgebildeter Flash. Aufruf: run_update.sh <firmware.bin> <schluessel.pem>
bin=$(realpath "$1"); key=$(realpath "$2")
cd "$(dirname "$0")" && t=$(mktemp -d) || exit 1
trap 'rm -rf "$t"' EXIT
../tools/signiere.py schluessel "$t/fremd.pem" >/dev/null && ../tools/signiere.py datei "$bin" "$t/gut.x4fw" --schluessel "$key" --privat && ../tools/signiere.py datei "$bin" "$t/fremd.x4fw" --schluessel "$t/fremd.pem" --privat >/dev/null &&
g++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -fsanitize=address,undefined -Ifake -I../src -I../include test_update.cpp /usr/lib/x86_64-linux-gnu/libmbedcrypto.so.16 -o "$t/t" && "$t/t" "$t/gut.x4fw" "$t/fremd.x4fw"
