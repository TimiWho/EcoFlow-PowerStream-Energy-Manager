#!/usr/bin/env python3
"""Hosttest des echten HW51-Codecs. Kein ESP, BLE oder Haus-MQTT-Zugriff.

python3 tests/check_powerstream.py
Optional: --include /pfad/zu/ArduinoJson/src fuer den echten JSON-Snapshot.
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SKETCH = ROOT / 'Software/ESP32_PowerStream'
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--include', type=Path)
parser.add_argument('--sanitize', action='store_true')
args = parser.parse_args()


def section(source, marker):
    start = source.index(marker)
    at = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[at] == '{') - (source[at] == '}')
        at += 1
    return source[start:at]


def compile_run(code, include=None, extra=None):
    with tempfile.TemporaryDirectory(prefix='powerstream-host-') as temp:
        directory = Path(temp)
        cpp, binary = directory / 'test.cpp', directory / 'check'
        cpp.write_text(code)
        for name, data in (extra or {}).items():
            (directory / name).write_bytes(data)
        command = [os.environ.get('CXX', 'g++'), '-std=c++17', '-O1', '-Wall', '-Wextra',
                   '-I' + str(SKETCH / 'src'), str(cpp), '-o', str(binary)]
        if include:
            command += ['-isystem', str(include.resolve())]
        if args.sanitize:
            command += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-g']
        subprocess.run(command, check=True)
        subprocess.run([str(binary)], cwd=directory, check=True)


frames = json.loads((ROOT / 'tests/powerstream_packets.json').read_text())['frames']
compile_run(r'''
#include "powerstream_protocol.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
int main() {
 const uint8_t sample[] = "123456789";
 assert(ps::crc8(sample,9) == 0xF4); assert(ps::crc16(sample,9) == 0xBB3D);
 ps::Packet auth; auth.version=2; auth.cmdId=0x86; auth.payload.assign(32,'A');
 assert(ps::permittedTx(auth)); const auto encoded=ps::encodePlain(auth);
 ps::Packet decoded; assert(ps::decodePlain(encoded.data(),encoded.size(),decoded));
 assert(decoded.payload == auth.payload && decoded.cmdId == 0x86);
 for (unsigned value=0;value<256;++value) {
   ps::Packet p; p.version=0x13;p.cmdSet=0x14;p.cmdId=value;p.dsrc=p.ddst=0;p.payload={8,1};
   assert(ps::permittedTx(p) == (value == 0x88 || value == 0x82));
 }
 ps::Packet ack;ack.version=0x13;ack.cmdSet=0x14;ack.cmdId=0x88;ack.dsrc=ack.ddst=0;
 ack.payload={8};ps::appendVarint(ack.payload,0xFFFFFFFFu);assert(ps::permittedTx(ack));
 ack.payload.push_back(0);assert(!ps::permittedTx(ack));
 ps::Packet mode;mode.version=0x13;mode.dsrc=mode.ddst=0;mode.cmdSet=0x14;mode.cmdId=0x82;
 mode.payload={0x08,0};assert(ps::permittedTx(mode));
 mode.payload={0x08,1};assert(ps::permittedTx(mode));
 mode.payload={0x08,2};assert(!ps::permittedTx(mode));
 mode.payload={0x08,1,0};assert(!ps::permittedTx(mode));
 mode.payload={0x08,1};mode.ddst=1;assert(!ps::permittedTx(mode));
 mode.ddst=0;mode.cmdId=0x81;assert(!ps::permittedTx(mode));
 auth.payload[1]='z';assert(!ps::permittedTx(auth));auth.payload.clear();assert(!ps::permittedTx(auth));
 ps::Packet wake;assert(ps::permittedTx(wake));wake.payload={0};assert(!ps::permittedTx(wake));
 ps::Packet marked; marked.version=0x13; marked.payload={1,0xBB,0xBB};
 auto sentinel=ps::encodePlain(marked); sentinel.resize(sentinel.size()-2);
 assert(ps::decodePlain(sentinel.data(),sentinel.size(),decoded));
 assert(decoded.payload == std::vector<uint8_t>{1});
 assert(ps::sentinelFrameSize(sentinel.data(),sentinel.size()) == 21);
 assert(ps::frameSize(sentinel.data(),sentinel.size()) == 37);
 sentinel.back()=0; assert(!ps::decodePlain(sentinel.data(),sentinel.size(),decoded));
 ps::Heartbeat hb;
 const uint8_t zero[] = {0x98,0x01,0x00}; // Feld 19 = 0
 assert(ps::decodeProto(zero,sizeof(zero),hb));assert(hb.present[19] && hb.field[19] == 0);
 assert(!hb.present[31]);
 const uint8_t soc[] = {0xF8,0x01,31};assert(ps::decodeProto(soc,sizeof(soc),hb));
 assert(hb.present[31] && !hb.present[19]); // neuer Heartbeat verjuengt keine alten Einzelwerte
 for (const auto& bad : std::vector<std::vector<uint8_t>>{{0},{0x98,0x01,0x80},{0x12,0xFF,0xFF},
       {0x09,1,2},{0x0D,1,2,3},{0x0B},{0x08,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,2}}) {
   assert(!ps::decodeProto(bad.data(),bad.size(),hb));assert(hb.present[31] && hb.field[31] == 31);
 }
 assert(ps::signed32(0xFFFFFFFFu) == -1);assert(ps::signed32(0xFFFFFF9Cu) == -100);
 assert(ps::signed32(0) == 0);assert(ps::signed32(0x7FFFFFFFu) == 2147483647);
 const uint8_t unknown[] = {0x12,2,0,0,0x1D,0,0,0,0};
 assert(ps::decodeProto(unknown,sizeof(unknown),hb));
 for (unsigned i=0;i<2;++i) {
   std::ifstream f(std::string("frame")+std::to_string(i)+".bin",std::ios::binary);
   std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)),{});
   assert(ps::decodePlain(b.data(),b.size(),decoded));
   assert(decoded.src==0x35 && decoded.dst==0x21 && decoded.cmdSet==0x14 && decoded.cmdId==(i?4:1));
   assert(ps::frameSize(b.data(),b.size()) == 5+((b.size()-5+15)/16)*16);
   if (!i) {
     assert(ps::decodeProto(decoded.payload.data(),decoded.payload.size(),hb));
     assert(hb.field[19]==60 && hb.field[24]==180 && hb.field[29]==0 && hb.field[31]==31);
     assert(hb.field[38]==240 && hb.field[48]==240 && hb.field[50]==0 && hb.field[52]==100);
   } else {
     ps::SystemHeartbeat system;
     assert(ps::decodeSystemHeartbeat(decoded.payload.data(),decoded.payload.size(),system));
     assert(system.hasValues());
     assert(system.upperLimit==100 && system.lowerLimit==0);
   }
   auto bad=b;bad[4]^=1;assert(!ps::decodePlain(bad.data(),bad.size(),decoded));
   bad=b;bad.back()^=1;assert(!ps::decodePlain(bad.data(),bad.size(),decoded));
   for (size_t n=0;n<b.size();++n) assert(!ps::decodePlain(b.data(),n,decoded));
 }
 const uint8_t systemBytes[] = {
   0x38, 0, 0x60, 0,                          // upper_limit und permanent_watts = 0
   0x8A, 0x04, 12,                            // verschachteltes Feld 65
   0xCD, 0x01, 0, 0, 0, 0,                    // f32_show_soc = 0
   0xDD, 0x02, 0, 0, 0x29, 0x42               // f32_lcd_show_soc = 42.25
 };
 ps::SystemHeartbeat system;
 assert(ps::decodeSystemHeartbeat(systemBytes,sizeof(systemBytes),system));
 assert(system.upperLimit==0 && system.permanentWatts==0 && system.lowerLimit==ps::SystemHeartbeat::missing);
 assert(system.displaySoc==0 && system.lcdSoc==42.25f);
 assert(!ps::decodeSystemHeartbeat(systemBytes,sizeof(systemBytes)-1,system));
 assert(system.lcdSoc==42.25f);
 std::cout<<"PowerStream-Codec OK: Referenzpakete, CRC/XOR, Protobuf, 0/fehlend/signiert, Laengen und spezifische TX-Freigabe.\n";
}
''', extra={f'frame{i}.bin': bytes.fromhex(x) for i, x in enumerate(frames)})

# Test the actual receive loop with identity crypto to isolate frame boundaries.
ble_source = (SKETCH / 'powerstream_ble.ino').read_text()
receive = '\n'.join(section(ble_source, name) for name in (
    'bool decodeReceived(const uint8_t* data', 'void processReceive() {',
    'void appendNotification(const uint8_t* data', 'void recoverPending() {'))
compile_run(r'''
#include "powerstream_protocol.h"
#include <cassert>
#include <iostream>
enum class Stage { Finished, Authentication, Ready };
Stage stage = Stage::Authentication;
std::vector<uint8_t> received;
unsigned skippedBytes = 0, receivedFrames = 0;
unsigned truncatedFrames = 0, readyFrameLogs = 0;
struct { unsigned errors = 0; } values;
void bridgePrintf(const char*, ...) {}
bool crypt(bool, const uint8_t* data, size_t length, std::vector<uint8_t>& body) {
    body.assign(data, data + length);
    return true;
}
void handle(const ps::Packet& packet) {
    assert(packet.src == 0x35 && packet.dst == 0x21 && packet.cmdId == 0x86);
    assert(packet.payload == std::vector<uint8_t>{0});
}
''' + receive + r'''
int main() {
    ps::Packet reply;
    reply.version = 2;
    reply.src = 0x35;
    reply.dst = 0x21;
    reply.cmdId = 0x86;
    reply.payload = {0};
    auto frame = ps::encodePlain(reply);
    frame.resize(ps::frameSize(frame.data(), frame.size()), 0);
    appendNotification(frame.data(), 7);
    assert(receivedFrames == 0 && received.size() == 7);
    appendNotification(frame.data() + 7, frame.size() - 7);
    assert(receivedFrames == 1 && received.empty());

    // The end of a damaged frame overlaps the start of the next genuine reply.
    received = frame;
    received.erase(received.end() - 5, received.end());
    received[10] ^= 1;
    received.insert(received.end(), frame.begin(), frame.end());
    processReceive();
    assert(receivedFrames == 2 && values.errors == 1 && received.empty());

    ps::Packet longPacket = reply;
    longPacket.payload.assign(458, 0x18);
    const auto incomplete = ps::encodePlain(longPacket);
    appendNotification(incomplete.data(), 253);
    assert(received.size() == 253);
    appendNotification(frame.data(), frame.size());
    assert(truncatedFrames == 1 && receivedFrames == 3 && received.empty());
    // Ein spaeterer Rahmen beginnt innerhalb der letzten Notification und
    // reicht nicht aus, um die falsche Vorderlaenge zu fuellen.
    received.assign(incomplete.begin(), incomplete.begin() + 403);
    received.insert(received.end(), frame.begin(), frame.end());
    assert(received.size() == 424);
    processReceive();
    assert(receivedFrames == 3);
    recoverPending();
    assert(truncatedFrames == 2 && receivedFrames == 4 && received.empty());
    appendNotification(incomplete.data(), 253);
    recoverPending();
    assert(truncatedFrames == 3 && receivedFrames == 4 && received.empty());
    std::cout << "PowerStream-RX OK: Fragmentierung, CRC-Fehler und Neustart am naechsten Header.\n";
}
''')

if args.include:
    source = (SKETCH / 'ESP32_PowerStream.ino').read_text()
    state = section(source, 'struct BridgeState {') + ';'
    identify = section(source, 'void identify(JsonDocument& doc, const char* type) {')
    readings = section(source, 'void fillReadings(JsonObject v, const BridgeState& s, bool valid, bool systemValid) {')
    fill = section(source, 'void fillState(JsonDocument& doc) {')
    history = section(source, 'void fillLastReadings(JsonDocument& doc) {')
    set_state = section(source, 'void bridgeSetState(const BridgeState& next) {')
    version = re.search(r'^#define v_gen "[^"\n]+"$', source, re.M).group() + "\n"
    compile_run(r'''
#include <ArduinoJson.h>
#include "powerstream_protocol.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <string>
using String=std::string;
uint32_t clockMs=100000;
uint32_t millis(){return clockMs;}
const uint32_t VALUE_FRESH_MS=15000;
const uint32_t SYSTEM_VALUE_FRESH_MS=45000;
const char FRIENDLY_NAME[]="EcoFlow PowerStream",clientName[]="powerstream";
bool updateActive=false;
struct {unsigned getFreeHeap() const{return 100000;}} ESP;
struct {int RSSI() const{return -71;}} WiFi;
''' + state + '\n' + version + r'''
BridgeState state, lastReadings;
BridgeState& current = state;
BridgeState bridgeGetState(){return current;}
#define portENTER_CRITICAL(mux) do {} while (false)
#define portEXIT_CRITICAL(mux) do {} while (false)
''' + '\n'.join((identify, readings, fill, history, set_state)) + r'''
int main(){
 current.connected=true;current.telemetryAt=99000;
 std::strcpy(current.phase,"Verbunden");
 for(unsigned field:{19u,24u,29u,31u,38u,48u,50u})current.heartbeat.present[field]=true;
 current.heartbeat.field[29]=0xFFFFFF9Cu; // -10 W, kein Fehlwert
 JsonDocument doc;fillState(doc);
 assert(!doc["val"]["ble_phase"].as<JsonString>().isStatic());
 assert(doc["val"]["telemetry_valid"].as<bool>());
 assert(doc["val"]["pv_w"].as<double>()==0 && doc["val"]["battery_soc"].as<int>()==0);
 assert(doc["val"]["battery_w"].as<double>()==-10.0);
 assert(doc["val"]["charge_limit_pct"].isNull());
 assert(doc["val"]["supply_priority"].as<int>()==0 && !doc["val"]["read_only"].as<bool>() && doc["val"]["supply_write"].as<bool>());
 std::string wire;serializeJson(doc,wire);JsonDocument check;assert(!deserializeJson(check,wire));
 assert(check["device"].as<std::string>()=="powerstream");
 current.connected=false;JsonDocument offline;fillState(offline);
 assert(!offline["val"]["telemetry_valid"].as<bool>() && offline["val"]["pv1_w"].isNull());
 current.connected=true;clockMs+=16000;JsonDocument old;fillState(old);
 assert(!old["val"]["telemetry_valid"].as<bool>() && old["val"]["supply_priority"].isNull());
 current.systemAt=clockMs;
 current.systemPackets=1;
 current.systemHeartbeat.permanentWatts=420;
 current.systemHeartbeat.displaySoc=0;
 JsonDocument systemOnly;fillState(systemOnly);
 assert(systemOnly["val"]["system_telemetry_valid"].as<bool>());
 assert(!systemOnly["val"]["telemetry_valid"].as<bool>());
 assert(systemOnly["val"]["pv1_w"].isNull());
 assert(systemOnly["val"]["load_set_w"].as<double>()==42);
 assert(!systemOnly["val"]["battery_display_soc"].isNull() && systemOnly["val"]["battery_display_soc"].as<double>()==0);
 clockMs+=45001; JsonDocument oldSystem;fillState(oldSystem);
 assert(!oldSystem["val"]["system_telemetry_valid"].as<bool>() && oldSystem["val"]["load_set_w"].isNull());
 bridgeSetState(current);
 bridgeSetState(BridgeState{}); // BLE-Neustart verwirft frische Sitzungsdaten.
 JsonDocument disconnected; fillState(disconnected); fillLastReadings(disconnected);
 assert(!disconnected["val"]["telemetry_valid"].as<bool>() && disconnected["val"]["pv_w"].isNull());
 assert(disconnected["last_received"]["power"]["age_s"].as<unsigned>() == 62);
 assert(!disconnected["last_received"]["power"]["pv_w"].isNull() && disconnected["last_received"]["power"]["pv_w"].as<double>() == 0);
 assert(disconnected["last_received"]["system"]["age_s"].as<unsigned>() == 45);
 assert(disconnected["last_received"]["system"]["load_set_w"].as<double>() == 42);
 assert(disconnected["last_received"]["system"]["pv_w"].isNull());
 std::cout<<"PowerStream-JSON OK: 0 W/0 %, fehlend, Vorzeichen, Alter/Offline und eigene String-Kopie.\n";
}
''', include=args.include)
else:
    print('JSON-Snapshot optional: denselben Aufruf mit --include /pfad/zu/ArduinoJson/src wiederholen.')
