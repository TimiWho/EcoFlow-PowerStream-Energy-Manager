#!/usr/bin/env python3
"""Tatsaechlichen gemeinsamen Ladebefehl-Parser ohne ESP-Hardware pruefen."""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'Software/ESP32_EcoFlow/ESP32_EcoFlow.ino').read_text()
def block(signature):
    start = source.index(signature)
    position = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[position] == '{') - (source[position] == '}')
        position += 1
    return source[start:position]


constants = '\n'.join(re.findall(r'^constexpr unsigned AC_CHARGE_\w+ = \d+;', source, re.MULTILINE))
function = '\n'.join((
    constants,
    block('bool isDeviceChargingSetpoint(unsigned watts) {'),
    block('bool parseChargingCommand(const char* command, unsigned& watts) {'),
))
cpp = '#include <cstring>\n#include <cassert>\n#include <string>\n#include <iostream>\n' + function + r'''
int main() {
  for (unsigned value = 150; value <= 1200; value += 50) {
    unsigned actual=0;
    assert(parseChargingCommand(("LADE"+std::to_string(value)).c_str(),actual));
    assert(actual==value);
  }
  for (const char* text : {"LADE", "LADE0", "LADE49", "LADE50", "LADE100", "LADE149", "LADE199", "LADE225",
       "LADE1201", "LADE1250", "LADE1300",
       "LADE2400", "LADE800W", "LADE800.0", "LADE-800", "LADE+800", "LADE 800",
       "LADE050", "LADE0200", "LADE99999999999999999999999", "LADE800x", "START", "", "XLADE800"}) {
    unsigned actual=777;
    assert(!parseChargingCommand(text,actual));
    assert(actual==777);
  }
  unsigned actual=0;
  assert(!parseChargingCommand(nullptr,actual));
  // Gelesene Geraetewerte muessen sich auch ausserhalb des manuellen Rasters zuruecksetzen lassen.
  for (unsigned value : {150u, 200u, 250u, 1250u, 2375u, 2400u}) {
    assert(isDeviceChargingSetpoint(value));
  }
  for (unsigned value : {0u, 50u, 100u, 149u, 2401u, 65535u}) {
    assert(!isDeviceChargingSetpoint(value));
  }
  std::cout << "Alle 22 Ladeschritte, Geraete-Sollwerte und ungueltige Eingaben geprueft.\n";
}
'''
with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary)
    (directory / 'check.cpp').write_text(cpp)
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', str(directory/'check.cpp'), '-o', str(directory/'check')], check=True)
    subprocess.run([str(directory/'check')], check=True)
# Beide Transportwege muessen denselben validierenden Parser benutzen.
assert 'parseChargingCommand(command.c_str(), watts)' in source
ble_source = (root/'Software/ESP32_EcoFlow/ecoflow_ble.ino').read_text()
assert 'parseChargingCommand(command.c_str(), watts)' in ble_source
assert 'isDeviceChargingSetpoint(watts)' in ble_source
assert 'isDeviceChargingSetpoint(chargeWatts)' in ble_source
