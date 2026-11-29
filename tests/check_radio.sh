#!/usr/bin/env bash
set -euo pipefail
test_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
radio_dir="$(mktemp -d)"
trap 'rm -rf "$radio_dir"' EXIT
cp "$test_root/Software/ESP32_EcoFlow/multiwifi.ino" "$radio_dir/multiwifi.cpp"
cp "$test_root/tests/radio_hostcheck/stubs.h" "$test_root/tests/radio_hostcheck/test.cpp" "$radio_dir/"
for header in WiFi.h WiFiMulti.h esp_wifi.h esp_bt.h Netzwerkprofil.h Netzwerk.h; do
  printf '#include "stubs.h"\n' > "$radio_dir/$header"
done
g++ -std=c++17 -Wall -Wextra -I"$radio_dir" "$radio_dir/test.cpp" -o "$radio_dir/check"
"$radio_dir/check"
