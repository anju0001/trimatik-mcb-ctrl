#!/bin/sh
# MQTT-Sender am PC prüfen: echter Code gegen einen kleinen Broker (test_mqtt.py), mit Speicherprüfung. Dauert etwa eine Minute.
cd "$(dirname "$0")" && t=$(mktemp -d) || exit 1
trap 'rm -rf "$t"' EXIT
[ -f ../include/version.h ] || { mkdir "$t/i"; echo '#define FW_VERSION "test"' > "$t/i/version.h"; }
g++ -std=c++17 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-unused-variable -pthread -fsanitize=address,undefined -Ifake -I../src -I../include -I"$t/i" test_mqtt.cpp -o "$t/t" && python3 -I test_mqtt.py "$t/t"
