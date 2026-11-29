#!/usr/bin/env bash
set -euo pipefail
test_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
otadir="$(mktemp -d)"
trap 'rm -rf "$otadir"' EXIT
cp "$test_root/Software/ESP32_EcoFlow/ElegantOTA.cpp" "$otadir/ElegantOTA.cpp"
cp "$test_root/tests/ota_hostcheck/ElegantOTA.h" "$test_root/tests/ota_hostcheck/test.cpp" "$otadir/"
g++ -std=c++17 -Wall -Wextra "$otadir/ElegantOTA.cpp" "$otadir/test.cpp" -o "$otadir/check"
"$otadir/check"
