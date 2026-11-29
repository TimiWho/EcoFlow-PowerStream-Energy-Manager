#!/usr/bin/env python3
"""Exercise the real snapshot builder after its local BridgeState has expired.

Uses ArduinoJson 7.4.2, with a host std::string in place of Arduino String.
Run: python3 tests/check_snapshot_lifetime.py --include /path/to/ArduinoJson/src
The standalone ArduinoJson.h release header is also supported.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def block(source, signature):
    start = source.index(signature)
    opening = source.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--include', required=True, type=Path)
parser.add_argument('--firmware', type=Path, default=ROOT / 'Software/ESP32_EcoFlow/ESP32_EcoFlow.ino')
parser.add_argument('--sanitize', action='store_true')
args = parser.parse_args()
source = args.firmware.read_text()
state = block(source, 'struct BridgeState {') + ';'
identify = block(source, 'void identify(JsonDocument& doc, const char* type) {')
fill = block(source, 'void fillState(JsonDocument& doc) {')
version = re.search(r'^#define v_gen "[^"\n]+"$', source, re.M).group() + "\n"
program = r'''
#include <ArduinoJson.h>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
static_assert(ARDUINOJSON_VERSION_MAJOR == 7 && ARDUINOJSON_VERSION_MINOR == 4 && ARDUINOJSON_VERSION_REVISION == 2, "Test pinned to ArduinoJson 7.4.2");
using String = std::string;
const char FRIENDLY_NAME[] = "EcoFlow DELTA 2 Max", clientName[] = "ecoflow";
const uint32_t VALUE_FRESH_MS = 15000;
bool updateActive = false;
uint32_t millis() { return 100000; }
struct { unsigned getFreeHeap() const { return 100000; } } ESP;
struct { int RSSI() const { return -71; } } WiFi;
''' + state + '\n' + version + r'''
BridgeState current;
BridgeState bridgeGetState() { return current; }
''' + identify + '\n' + fill + r'''
__attribute__((noinline)) unsigned clobberStack() {
    volatile unsigned char scratch[8192];
    unsigned sum = 0;
    for(unsigned i = 0; i < sizeof(scratch); ++i) { scratch[i] = 0xff; sum += scratch[i]; }
    return sum;
}
int main() {
    current.connected = true;
    current.pdAt = current.acAt = 99000;
    current.soc = current.input = current.output = current.acInput = current.acOutput = 0;
    current.charge = current.original = 400;
    for(const char* phase : {"Verbunden", "Manuell beendet", "Warte auf Wiederverbindung"}) {
        std::strcpy(current.phase, phase);
        current.userStopped = std::strcmp(phase, "Manuell beendet") == 0;
        JsonDocument doc;
        fillState(doc); // the real function's const local BridgeState is now gone
        assert(!doc["val"]["ble_phase"].as<JsonString>().isStatic());
        assert(clobberStack() != 0);
        std::string wire;
        serializeJson(doc, wire);
        JsonDocument decoded;
        assert(!deserializeJson(decoded, wire));
        assert(std::strcmp(decoded["val"]["ble_phase"].as<const char*>(), phase) == 0);
        assert(decoded["val"]["user_stopped"].as<bool>() == current.userStopped);
        assert(decoded["val"]["soc"].as<int>() == 0);
        assert(decoded["val"]["ac_input_w"].as<int>() == 0);
        assert(decoded["val"]["pending_charge_w"].isNull());
        assert(decoded["val"]["pd_valid"].as<bool>());
        assert(decoded["val"]["ac_valid"].as<bool>());
        assert(decoded["version"].as<std::string>() == v_gen);
    }
    std::cout << "Snapshot lifetime OK: phase copied, stable after return/stack overwrite; zero values and JSON contract preserved.\n";
}
'''
with tempfile.TemporaryDirectory(prefix='ecoflow-snapshot-') as temp:
    cpp, binary = Path(temp) / 'test.cpp', Path(temp) / 'test'
    cpp.write_text(program)
    command = [os.environ.get('CXX', 'g++'), '-std=c++17', '-O1', '-g',
               '-I' + str(args.include.resolve()), str(cpp), '-o', str(binary)]
    if args.sanitize:
        command += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    subprocess.run(command, check=True)
    subprocess.run([str(binary)], check=True)
