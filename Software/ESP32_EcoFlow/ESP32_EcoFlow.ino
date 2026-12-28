/*
████████╗██╗███╗   ███╗██╗██╗    ██╗██╗  ██╗ ██████╗
╚══██╔══╝██║████╗ ████║██║██║    ██║██║  ██║██╔═══██╗
   ██║   ██║██╔████╔██║██║██║ █╗ ██║███████║██║   ██║
   ██║   ██║██║╚██╔╝██║██║██║███╗██║██╔══██║██║   ██║
   ██║   ██║██║ ╚═╝ ██║██║╚███╔███╔╝██║  ██║╚██████╔╝
   ╚═╝   ╚═╝╚═╝     ╚═╝╚═╝ ╚══╝╚══╝ ╚═╝  ╚═╝ ╚═════╝
 ===================================================================================
  FUNCTION: EcoFlow DELTA 2 Max - lokale Bluetooth-Anmeldung und Messwerte
  ZIEL:     Bewaehrte BLE-Ladebefehle ueber MQTT; Firmware bequem per WLAN laden.
 ===================================================================================
 * PROJEKT:     EcoFlow ESP32-S3 BLE / MQTT / OTA
 * AUTHOR:      TimiWho
 * VERSION:     zentrale Kennung v_gen unter diesem Kopf
 * UPDATED:     27.11.2026
 ===================================================================================
 * BESCHREIBUNG:
 * DELTA anhand ihrer Seriennummer suchen, verschluesselte Sitzung aufbauen,
 * am verknuepften Konto anmelden und Messwerte empfangen. Handbetrieb und
 * Node-RED setzen LADE150 bis LADE1200 in 50-W-Schritten; ZURUECK stellt den
 * anfangs gelesenen Wert her.
 * ENDE schaltet Bluetooth ab; START wiederholt den Test ohne USB-Reset.
 * CPU aktiv 160 MHz, nach ENDE 80 MHz. Chiptemperatur alle 10 Sekunden.
 *
 * TECHNISCHE FEATURES:
 * 1. Getrennte Arbeitstasks
 *    Scan / BLE koennen warten, waehrend HTTP und MQTT weiter bearbeitet werden.
 *    Meldungen ueber Queue, Zustandskopien geschuetzt; kein Netzwerk im BLE-Callback.
 * 2. MQTT nach Projektstandard
 *    ACT-Sammelstatus alle 5 s, WDOG 60 s, LWT offline, Node-RED-Watchdog 90 s.
 *    INFO / HELP / Boot nicht retained. Alte retained Befehle werden abgewiesen.
 * 3. MultiWiFi, DHCP, WLAN-Modem-Sleep fuer BLE-Koexistenz
 *    Core 2.0.17 benoetigt MIN_MODEM bei BLE. Nur fuer OTA nach BLE-Ende aus.
 *    Wiederverbindungen per millis-Timer. WiFiMulti und MQTT enthalten begrenzte
 *    blockierende Bibliotheksaufrufe; daher keine Echtzeitgarantie.
 * 4. Firmware-Upload
 *    ElegantOTA /update und ArduinoOTA, bestehende SSR1-Zugangsdaten.
 *    BLE pausiert vor dem Schreiben. Nach Erfolg Neustart, bei Fehler Weiterbetrieb.
 * 5. Wiederverbindungen
 *    BLE-Fehler starten nach 30 s einen neuen Versuch; ENDE bleibt manuell beendet.
 *    Kein Ladebefehl wird bei Neustart oder Wiederverbindung automatisch wiederholt.
 *
 * HARDWARE-MAPPING (ESP32-S3-Zero)
 * ---------------------------------------------------------------------------------
 * PIN / GPIO   | FUNKTION           | DETAILS / POLARITAET
 * USB D-/D+    | USB 19/20          | Native USB, 115200 Baud, CDC/JTAG
 * GPIO21       | WS2812 Status   | RGB-LED auf dem ESP32-S3-Zero
 * intern       | WLAN / BLE         | Funk; keine Relais / Schaltausgaenge
 * intern       | Temperatursensor   | Chiptemperatur, nicht Oberflaechentemperatur
 *
 * DESIGN / SCHNITTSTELLE
 * ---------------------------------------------------------------------------------
 * ecoflow/action  -> START, ENDE, LADE150..LADE1200 (50 W), ZURUECK, STATUS,
 *                    HELP/HILFE, VERSION, chipID, chipIP, RESET (Klartext)
 * ecoflow/respond -> ArduinoJson 7: ACT, WDOG, INFO, ERROR
 * HTML Upload     -> http://<ESP-IP>/update, ArduinoOTA: esp32-ecoflow
 * V1.4.1 korrigiert den V1.4-Bootloop durch WIFI_PS_NONE beim BLE-Start.
 * V1.3 BLE-Basis am Geraet bestaetigt; Netzwerk / OTA benoetigen Praxistest.
 * Arduino-ESP32 2.0.17 mit Bluedroid, USB CDC/JTAG, CDC On Boot an, Flash 4MB,
 * Partition Minimal SPIFFS (1.9MB APP with OTA/128KB SPIFFS), PSRAM Disabled.
 * Profilwahl in config_active.h; private Angaben in Zugangsdaten.h.
 * MQTT-Logik in dieser Haupt-INO, BLE in ecoflow_ble.ino; Tabs nach Vorlage.
 * Details und Quellen in README.md sowie den beiliegenden Lizenzen.
 ===================================================================================
 */

//=================================================
// Version - genau eine Firmwarekennung fuer Start, MQTT und Dokumentation
#define v_gen "V1.4.11_JSON"

//=================================================
// Python Build - explizit ESP32-S3, niemals das klassische esp32-Profil verwenden.
// python board <esp32s3>

//=================================================
// Includes - Bibliotheken und lokale Protokollbausteine
#include <Arduino.h>
#include "src/status_led.h"
#include <ArduinoJson.h>
#if ARDUINOJSON_VERSION_MAJOR != 7
  #error "ArduinoJson 7 erforderlich (getestet: 7.4.2)."
#endif
#include <WiFi.h>
#include <WiFiMulti.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include <esp_wifi.h>
#include <esp_bt.h>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <BLERemoteCharacteristic.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <freertos/stream_buffer.h>
#include <atomic>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <vector>
#include <memory>
#include <set>
#include <cstdarg>
#define ELEGANTOTA_USE_ASYNC_WEBSERVER 0
#include "ElegantOTA.h"
#include "src/mqtt/PubSubClient.h"
#include "src/crypto/ecoflow_crypto.h"
#include "src/crypto/ecoflow_keytable.h"
#include "src/crypto/ecoflow_proto.h"
#include "src/crypto/uECC.h"

//=================================================
// Private Angaben einschliesslich MQTT-Broker aus Zugangsdaten.h lesen.
// Ohne private Datei ist der GitHub-Stand kompilierbar, aber nicht konfiguriert.
#if __has_include("Zugangsdaten.h")
  #include "Zugangsdaten.h"
  #ifndef MQTT_BROKER_HOST
    #error "MQTT_BROKER_HOST in Zugangsdaten.h setzen (IP oder Hostname ohne Port)."
  #endif
  #pragma message("EcoFlow: private Zugangsdaten geladen")
#else
  #define WLAN_SSIDS {"WLAN_EINTRAGEN"}
  #define WLAN_PASSWOERTER {"WLAN_PASSWORT_EINTRAGEN"}
  #define HTTP_OTA_USER "admin"
  #define HTTP_OTA_PASS ""
  #define ARDUINO_OTA_PASS HTTP_OTA_PASS
  #define MQTT_BROKER_HOST "mqtt-broker.invalid"
  #define ECOFLOW_USER_ID_WERT ""
  #define ECOFLOW_SERIAL_WERT ""
  #define ECOFLOW_BLE_ADDRESS_WERT ""
  #pragma message("EcoFlow: Zugangsdaten.h fehlt; keine Anmeldung / kein OTA")
#endif

//=================================================
// Standortprofil - genau eine Include-Zeile in config_active.h aktivieren.
#include "config_active.h"

//=================================================
// WiFi Credentials - gemeinsame Liste, private Werte ausserhalb von Git.
const char* ak_ssid[] = WLAN_SSIDS;
const char* ak_pass[] = WLAN_PASSWOERTER;
const size_t ssid_count = sizeof(ak_ssid) / sizeof(ak_ssid[0]);

//=================================================
// MQTT Network - Broker ohne Anmeldung bestaetigt.
// Identitaet, Hostname, Topics und OTA-Zugang gelten fuer alle Standortprofile.
// Broker aus Zugangsdaten.h, IP-Daten aus dem aktiven Standortprofil.
const char clientName[] = "ecoflow";
const char LanHost[] = "esp32-ecoflow";
const char subscrAction[] = "ecoflow/action";
const char subscrRespond[] = "ecoflow/respond";
const char client_password[] = ARDUINO_OTA_PASS;
const char mqtt_user[] = "";
const char mqtt_password[] = "";
const char mqtt_server[] = MQTT_BROKER_HOST;
static_assert(sizeof(mqtt_server) > 1, "MQTT_BROKER_HOST muss befuellt sein.");
const uint16_t mqtt_port = 1883;

//=================================================
// HTTP OTA und Friendly Name
const char ELEGANT_USER[] = HTTP_OTA_USER;
const char ELEGANT_PASS[] = HTTP_OTA_PASS;
const char FRIENDLY_NAME[] = "EcoFlow DELTA 2 Max";

//=================================================
// Hardware und private BLE-Anmeldung
// Keine Relais, Taster oder externen GPIOs. Nur native USB, BLE und WLAN.
const char ECOFLOW_USER_ID[] = ECOFLOW_USER_ID_WERT;
const char ECOFLOW_SERIAL[] = ECOFLOW_SERIAL_WERT;
const char ECOFLOW_BLE_ADDRESS[] = ECOFLOW_BLE_ADDRESS_WERT;

//=================================================
// Zeitparameter, Puffer und Taskgroesse
const uint32_t WIFI_RETRY_MS = 10000UL;
const uint32_t MQTT_RECONNECT_MS = 5000UL;
const uint32_t MQTT_ALIVE_MS = 60000UL;   // Node-RED-Watchdog: 90 s.
const uint32_t MQTT_STATE_MS = 5000UL;
const uint32_t BLE_RETRY_MS = 30000UL;
const uint32_t VALUE_FRESH_MS = 15000UL;
const uint32_t UPDATE_IDLE_MS = 60000UL;
const size_t JSON_BUFFER_SIZE = 2048;
const uint32_t BLE_TASK_STACK = 16384;

//=================================================
// Gemeinsamer Zustand und Funktionsdeklarationen statt separater API-Header
struct BridgeState {
  char phase[32] = "Start";
  bool connected = false;
  bool userStopped = false;
  int soc = -1, input = -1, output = -1, acInput = -1, acOutput = -1;
  int charge = -1, original = -1, pending = -1;
  uint32_t pdAt = 0, acAt = 0, chargeAt = 0, packets = 0, errors = 0;
  float temperature = 0;
  uint32_t cpuMHz = 0;
};
void bridgeSetState(const BridgeState& state);
BridgeState bridgeGetState();
void bridgePrintf(const char* format, ...) __attribute__((format(printf, 1, 2)));
void bridgePrintln(const char* text = "");
bool bridgeTakeCommand(char* command, size_t size);
bool bridgePauseRequested();
void bridgeSetPaused(bool paused);
void setupNetwork();
void pollNetwork();
bool setWiFiForBluetooth(bool bluetoothAllowed);
void setup_wifi();
void poll_wifi();
void setup_ota();
void poll_ota();
bool prepareUpdate();
void updateProgress(size_t current, size_t total);
void endUpdate(bool success);

void beginTest();
void pollTest();
static void startBluetoothTest();

//=================================================
// Gemeinsame Ladebefehl-Pruefung fuer MQTT und USB/PuTTY.
// Nur kanonische Dezimalwerte 150..1200 W in 50-W-Schritten; keine Teilzahlen,
// Einheiten oder Vorzeichen akzeptieren. Erst nach Erfolg den Ausgabewert setzen.
constexpr unsigned AC_CHARGE_MIN_W = 150;
constexpr unsigned AC_CHARGE_TEST_MAX_W = 1200;
constexpr unsigned AC_CHARGE_TEST_STEP_W = 50;
constexpr unsigned AC_CHARGE_DEVICE_MAX_W = 2400;

// Ein vom Geraet gelesener Originalwert kann ausserhalb der manuellen Stufen liegen.
bool isDeviceChargingSetpoint(unsigned watts) {
  return watts >= AC_CHARGE_MIN_W && watts <= AC_CHARGE_DEVICE_MAX_W;
}

bool parseChargingCommand(const char* command, unsigned& watts) {
  if (command == nullptr) return false;
  const size_t length = strlen(command);
  if (length < 7 || length > 8 || strncmp(command, "LADE", 4) != 0 || command[4] == '0') return false;
  unsigned value = 0;
  for (size_t i = 4; i < length; ++i) {
    if (command[i] < '0' || command[i] > '9') return false;
    value = value * 10 + static_cast<unsigned>(command[i] - '0');
  }
  if (value < AC_CHARGE_MIN_W || value > AC_CHARGE_TEST_MAX_W || value % AC_CHARGE_TEST_STEP_W != 0) return false;
  watts = value;
  return true;
}

//=================================================
// MQTT / Webstatus und Netzwerkschnittstelle
namespace network {
// Prototypen innerhalb des Namensraums verhindern Arduino-Autoprototypen
// vor der Definition der geraetespezifischen Datentypen.
void identify(JsonDocument& doc, const char* type);
bool publish(JsonDocument& doc, bool retained = false);
void info(const char* sensor, const String& value, const char* type = "INFO");
void alive(bool retained = false);
void fillState(JsonDocument& doc);
bool publishState();
bool webAuth();
void handleCommand(String command);
void mqttCallback(char*, uint8_t* payload, unsigned length);
void setupWeb();
void connectMqtt();
void drainLogs();
WebServer server(80);
// Core 2.0.17: TCP-Verbindungszeit ueber den vorhandenen connect-Overload begrenzen.
class TimedWiFiClient : public WiFiClient {
 public:
  int connect(IPAddress ip, uint16_t port) override { return WiFiClient::connect(ip, port, 1200); }
  int connect(const char* host, uint16_t port) override { return WiFiClient::connect(host, port, 1200); }
};
TimedWiFiClient socketClient;
PubSubClient mqtt(socketClient);
QueueHandle_t commandQueue = nullptr, logQueue = nullptr;
portMUX_TYPE stateMux = portMUX_INITIALIZER_UNLOCKED;
BridgeState state, lastReadings;
std::atomic<bool> pauseRequested(false), paused(false);
struct Command { char text[32]; };
struct Log { char text[224]; };
String recentLog[24];
unsigned logIndex = 0;
bool servicesStarted = false, mqttReady = false, bootPending = true;
bool updateActive = false, updateSuccess = false;
// WS2812 am ESP32-S3-Zero. Fuer andere Platinen im Build oder in der
// privaten Zugangsdaten.h ueberschreiben. -1 schaltet die Anzeige ab.
#ifndef ECOFLOW_STATUS_LED_PIN
#define ECOFLOW_STATUS_LED_PIN 21
#endif
// 1: RGB fuer die beiden getesteten Platinen, 0: GRB fuer andere LED-Varianten.
#ifndef ECOFLOW_STATUS_LED_RGB
#define ECOFLOW_STATUS_LED_RGB 1
#endif
StatusLed statusLed(ECOFLOW_STATUS_LED_PIN, ECOFLOW_STATUS_LED_RGB);
uint32_t lastMqttAttempt = 0, lastAlive = 0, lastState = 0, updateAt = 0;
uint32_t restartAt = 0;
String lastUpdateError;
String mqttId;

//=================================================
// Alle JSON-Pakete mit ArduinoJson. INFO bleibt non-retained auf respond.
void identify(JsonDocument& doc, const char* type) {
  doc["type"] = type; doc["label"] = FRIENDLY_NAME;
  doc["device"] = clientName; doc["status"] = "online";
}
bool publish(JsonDocument& doc, bool retained) {
  if (!mqttReady || !mqtt.connected() || doc.overflowed()) return false;
  char buffer[JSON_BUFFER_SIZE];
  if (measureJson(doc) >= sizeof(buffer)) return false;
  const size_t size = serializeJson(doc, buffer, sizeof(buffer));
  return mqtt.publish(subscrRespond, reinterpret_cast<const uint8_t*>(buffer), size, retained);
}
void info(const char* sensor, const String& value, const char* type) {
  JsonDocument doc;
  identify(doc, type); doc["sensor"] = sensor; doc["val"] = value;
  publish(doc);
}
void alive(bool retained) {
  JsonDocument doc;
  identify(doc, "WDOG"); doc["val"] = "online";
  publish(doc, retained);
}

// Millis-Differenzen bleiben auch beim Zaehlerueberlauf korrekt.
void fillState(JsonDocument& doc) {
  const BridgeState s = bridgeGetState();
  const bool pdValid = s.connected && s.pdAt && millis() - s.pdAt <= VALUE_FRESH_MS;
  const bool acValid = s.connected && s.acAt && millis() - s.acAt <= VALUE_FRESH_MS;
  identify(doc, "ACT"); doc["sensor"] = "delta2max";
  JsonObject v = doc["val"].to<JsonObject>();
  auto number = [&](const char* key, int value) { if (value >= 0) v[key] = value; else v[key] = nullptr; };
  v["ble_connected"] = s.connected;
  // s ist lokal und const: ArduinoJson 7.4.2 behandelt sein char-Array sonst
  // wie ein dauerhaftes Literal. Vor der spaeteren Serialisierung kopieren.
  v["ble_phase"] = String(s.phase);
  v["user_stopped"] = s.userStopped;
  v["pd_valid"] = pdValid; v["ac_valid"] = acValid;
  number("soc", s.soc);
  number("input_w", s.input);
  number("output_w", s.output);
  number("ac_input_w", s.acInput);
  number("ac_output_w", s.acOutput);
  number("charge_limit_w", s.charge);
  number("original_charge_w", s.original);
  number("pending_charge_w", s.pending);
  if (s.pdAt) v["pd_age_s"] = (millis() - s.pdAt) / 1000; else v["pd_age_s"] = nullptr;
  if (s.acAt) v["ac_age_s"] = (millis() - s.acAt) / 1000; else v["ac_age_s"] = nullptr;
  v["chip_c"] = s.temperature; v["cpu_mhz"] = s.cpuMHz;
  v["packets"] = s.packets; v["packet_errors"] = s.errors;
  v["uptime_s"] = millis() / 1000; v["free_heap"] = ESP.getFreeHeap();
  v["wifi_rssi"] = WiFi.RSSI(); v["update_active"] = updateActive;
  doc["version"] = v_gen;
}
// Letzte Messstaende fuer HTTP /api/status, auch nach einem BLE-Neustart.
void fillLastReadings(JsonDocument& doc) {
  BridgeState last;
  BridgeState live;
  portENTER_CRITICAL(&stateMux);
  last = lastReadings;
  live = state;
  portEXIT_CRITICAL(&stateMux);

  const uint32_t now = millis();
  JsonObject history = doc["last_received"].to<JsonObject>();
  auto group = [&](const char* key, uint32_t receivedAt, uint32_t liveAt) {
    if (!receivedAt) {
      history[key] = nullptr;
      return JsonObject{};
    }
    const uint32_t age = now - receivedAt;
    JsonObject readings = history[key].to<JsonObject>();
    readings["age_s"] = age / 1000;
    readings["valid"] = live.connected && liveAt == receivedAt && age <= VALUE_FRESH_MS;
    return readings;
  };
  if (JsonObject power = group("power", last.pdAt, live.pdAt)) {
    power["soc"] = last.soc;
    power["input_w"] = last.input;
    power["output_w"] = last.output;
  }
  if (JsonObject ac = group("ac", last.acAt, live.acAt)) {
    ac["ac_input_w"] = last.acInput;
    ac["ac_output_w"] = last.acOutput;
  }
  if (JsonObject charging = group("charging", last.chargeAt, live.chargeAt)) {
    charging["charge_limit_w"] = last.charge;
  }
}

bool publishState() {
  JsonDocument doc; fillState(doc); return publish(doc, true);
}

bool webAuth() {
  if (server.authenticate(ELEGANT_USER, ELEGANT_PASS)) return true;
  server.requestAuthentication(); return false;
}

void handleCommand(String command) {
  command.trim(); command.toUpperCase();
  if (command == "HELP" || command == "HILFE") {
    JsonDocument doc; identify(doc, "INFO"); doc["sensor"] = "commands";
    JsonArray list = doc["val"].to<JsonArray>();
    list.add("START"); list.add("ENDE");
    for (unsigned watts = AC_CHARGE_MIN_W; watts <= AC_CHARGE_TEST_MAX_W; watts += AC_CHARGE_TEST_STEP_W) {
      list.add(String("LADE") + watts);
    }
    for (const char* c : {"ZURUECK", "STATUS", "HELP", "VERSION", "chipID", "chipIP", "RESET"}) list.add(c);
    publish(doc); return;
  }
  if (command == "VERSION") { info("version", v_gen); return; }
  if (command == "CHIPID") { info("chipID", WiFi.macAddress()); return; }
  if (command == "CHIPIP") { info("chipIP", WiFi.localIP().toString()); return; }
  if (updateActive || restartAt) { info("command", "Update / Neustart aktiv. Befehl nicht ausgefuehrt.", "ERROR"); return; }
  if (command == "RESET") {
    info("reset", "restarting"); restartAt = millis() + 750; pauseRequested.store(true); return;
  }
  if (command == "STATUS") {
    // STATUS darf keinen alten Sensorcache neu als retained Messung veroeffentlichen.
    JsonDocument doc; fillState(doc); doc["type"] = "INFO";
    publish(doc); return;
  }
  unsigned watts = 0;
  bool known = parseChargingCommand(command.c_str(), watts);
  for (const char* c : {"START", "ENDE", "ZURUECK"})
    if (command == c) known = true;
  if (!known) {
    info("command", command.startsWith("LADE")
         ? "Ladebefehl ungueltig. LADE150 bis LADE1200 in 50-W-Schritten."
         : "Unbekannter Befehl. HELP zeigt die Befehle.", "ERROR");
    return;
  }
  Command queued{}; command.toCharArray(queued.text, sizeof(queued.text));
  if (!xQueueSend(commandQueue, &queued, 0)) info("command", "Befehlswarteschlange voll.", "ERROR");
  else info("command", "ANGENOMMEN: " + command); // Erst Geraeterueckmeldung bestaetigt Uebernahme.
}
void mqttCallback(char*, uint8_t* payload, unsigned length) {
  if (mqtt.messageRetained) {
    info("command", "Gespeicherter Retain-Befehl ignoriert. Erneut ohne Retain senden.", "ERROR"); return;
  }
  if (!length || length >= 32 || memchr(payload, 0, length)) {
    info("command", "Ungueltige Befehlslaenge.", "ERROR"); return;
  }
  char command[32]; memcpy(command, payload, length); command[length] = 0;
  handleCommand(command);
}

void setupWeb() {
  server.on("/", HTTP_GET, []() {
    if (!webAuth()) return;
    server.send_P(200, "text/html; charset=utf-8", R"HTML(<!doctype html>
<html lang="de"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>EcoFlow DELTA 2 Max</title>
<style>
body{background:#171b20;color:#edf2f7;font:17px system-ui;max-width:820px;margin:30px auto;padding:16px}
a{color:#72cfa5}pre{white-space:pre-wrap;overflow-wrap:anywhere;background:#252c34;padding:16px;border-radius:12px}
h1{font-size:23px}h2{font-size:18px}details{margin:16px 0}small{color:#f2c987}
</style>
<h1>ECOFLOW DELTA 2 MAX · ESP32-S3</h1>
<p><a href="/update">FIRMWARE HOCHLADEN</a> · <a href="/api/status">JSON-STATUS</a></p>
<p id="status">Lade Status …</p>
<h2>LETZTE EMPFANGENE WERTE</h2>
<small>Bei einer BLE-Unterbrechung bleiben diese Werte mit ihrem Alter sichtbar.</small>
<pre id="history">Warte auf Messwerte …</pre>
<details><summary>LIVE-STATUS</summary><pre id="s"></pre></details>
<details><summary>DIAGNOSE</summary><pre id="l"></pre></details>
<script>
const fields = {
  soc: ['Akku', '%'], input_w: ['Eingang gesamt', 'W'], output_w: ['Ausgang gesamt', 'W'],
  ac_input_w: ['AC-Eingang', 'W'], ac_output_w: ['AC-Ausgang', 'W'],
  charge_limit_w: ['Lade-Sollwert', 'W']
};
const byId = id => document.getElementById(id);
const format = new Intl.NumberFormat('de-AT', {maximumFractionDigits: 2});
let lastReceived = {};
let lastStatusAt = 0;
function displayGroup(title, values, elapsed, offline) {
  if (!values) return title + ': noch keine Werte empfangen';
  const lines = [title + ' · ' + ((!offline && values.valid) ? 'AKTUELL' : 'VERALTET') + ' · vor ' + (values.age_s + elapsed) + ' s'];
  for (const [key, [label, unit]] of Object.entries(fields)) {
    const value = values[key];
    if (value == null) continue;
    lines.push(label + ': ' + (typeof value === 'number' ? format.format(value) : value) + (unit ? ' ' + unit : ''));
  }
  return lines.join('\n');
}
function showHistory(elapsed = 0, offline = false) {
  byId('history').textContent = [
    displayGroup('Akku & Gesamtleistung', lastReceived.power, elapsed, offline),
    displayGroup('AC-Leistung', lastReceived.ac, elapsed, offline),
    displayGroup('Lade-Sollwert', lastReceived.charging, elapsed, offline)
  ].join('\n\n');
}
async function refresh() {
  try {
    const reply = await fetch('/api/status', {cache: 'no-store'});
    if (!reply.ok) throw Error(reply.status);
    const data = await reply.json();
    const v = data.val;
    const {last_received, ...live} = data;
    lastReceived = last_received;
    lastStatusAt = performance.now();
    byId('status').textContent = 'BLE: ' + v.ble_phase + ' · Firmware ' + data.version;
    showHistory();
    byId('s').textContent = JSON.stringify(live, null, 2);
  } catch (e) {
    byId('status').textContent = 'ESP nicht erreichbar. Angezeigte Werte sind veraltet.';
    const elapsed = Math.floor((performance.now() - lastStatusAt) / 1000);
    showHistory(elapsed, true);
    return;
  }
  try {
    const log = await fetch('/api/log', {cache: 'no-store'});
    if (log.ok) byId('l').textContent = await log.text();
  } catch (e) { byId('l').textContent = 'Diagnose momentan nicht erreichbar.'; }
}
refresh(); setInterval(refresh, 3000);
</script></html>)HTML");
  });
  server.on("/api/status", HTTP_GET, []() {
    if (!webAuth()) return;
    JsonDocument doc; fillState(doc); fillLastReadings(doc);
    doc["mqtt_connected"] = mqttReady && mqtt.connected();
    doc["ip"] = WiFi.localIP().toString();
    doc["update_ready"] = paused.load();
    if (doc.overflowed()) { server.send(503, "text/plain", "Speicher fuer JSON nicht verfuegbar"); return; }
    String json; serializeJson(doc, json); server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", json);
  });
  server.on("/api/log", HTTP_GET, []() {
    if (!webAuth()) return;
    String text; text.reserve(5500);
    for (unsigned i = 0; i < 24; ++i) text += recentLog[(logIndex + i) % 24] + '\n';
    server.sendHeader("Cache-Control", "no-store"); server.send(200, "text/plain; charset=utf-8", text);
  });
  ElegantOTA.onPrepare(prepareUpdate);
  ElegantOTA.onStart([]() { bridgePrintln("HTML-Upload gestartet. Bluetooth ist pausiert."); });
  ElegantOTA.onProgress(updateProgress);
  ElegantOTA.onEnd(endUpdate);
  ElegantOTA.setAutoReboot(false);
  ElegantOTA.begin(&server, ELEGANT_USER, ELEGANT_PASS);
  server.onNotFound([]() { server.send(404, "text/plain", "Nicht gefunden"); });
  server.begin(); MDNS.addService("http", "tcp", 80);
}

void connectMqtt() {
  JsonDocument will;
  identify(will, "WDOG"); will["status"] = "offline"; will["val"] = "offline";
  if (will.overflowed()) { bridgePrintln("MQTT: Speicher fuer JSON-LWT nicht verfuegbar."); return; }
  char text[384]; serializeJson(will, text, sizeof(text));
  if (!mqtt.connect(mqttId.c_str(), nullptr, nullptr, subscrRespond, 1, true, text)) return;
  if (!mqtt.subscribe(subscrAction, 0)) { mqtt.disconnect(); return; }
  mqttReady = true;
  bridgePrintln("MQTT verbunden und Befehlsabo eingerichtet.");
  alive(true);
  if (bootPending) {
    JsonDocument doc; identify(doc, "INFO");
    doc["status"] = "reboot"; doc["val"] = "reboot"; doc["sensor"] = "boot";
    doc["version"] = v_gen;
    if (publish(doc)) bootPending = false;
  }
  publishState(); lastState = millis(); lastAlive = millis();
}

void drainLogs() {
  Log log;
  for (unsigned i = 0; i < 20 && xQueueReceive(logQueue, &log, 0); ++i) {
    recentLog[logIndex++ % 24] = log.text;
    // Laufende Messwerte werden als Sammel-ACT gesendet. Diagnosen bleiben INFO.
    if (!strncmp(log.text, "MESSWERT", 8) || !strncmp(log.text, "GERAETE-SOLLWERT", 15)
        || !strncmp(log.text, "SCAN", 4) || !strncmp(log.text, "ESP32:", 6)
        || !strncmp(log.text, "Empfang aktiv", 13) || !log.text[0]) continue;
    const bool error = strstr(log.text, "ZEITLIMIT") || strstr(log.text, "fehlgeschlagen")
        || strstr(log.text, "abgelehnt") || strstr(log.text, "konnte nicht")
        || strstr(log.text, "Bitte ") || strstr(log.text, "noch unbekannt");
    info("ble_message", log.text, error ? "ERROR" : "INFO");
  }
}
} // namespace network

using namespace network;

//=================================================
// Snapshot-Kopie ohne Netzwerkzugriffe aus dem Bluetooth-Task.
void bridgeSetState(const BridgeState& next) {
  portENTER_CRITICAL(&stateMux);
  state = next;
  if (next.pdAt) {
    lastReadings.pdAt = next.pdAt;
    lastReadings.soc = next.soc;
    lastReadings.input = next.input;
    lastReadings.output = next.output;
  }
  if (next.acAt) {
    lastReadings.acAt = next.acAt;
    lastReadings.acInput = next.acInput;
    lastReadings.acOutput = next.acOutput;
  }
  if (next.chargeAt) {
    lastReadings.chargeAt = next.chargeAt;
    lastReadings.charge = next.charge;
  }
  portEXIT_CRITICAL(&stateMux);
}
BridgeState bridgeGetState() {
  BridgeState copy; portENTER_CRITICAL(&stateMux); copy = state; portEXIT_CRITICAL(&stateMux); return copy;
}
void bridgePrintf(const char* format, ...) {
  Log log{}; va_list args; va_start(args, format);
  vsnprintf(log.text, sizeof(log.text), format, args); va_end(args);
  Serial.print(log.text);
  const size_t n = strlen(log.text);
  if (n && log.text[n - 1] == '\n') log.text[n - 1] = 0;
  if (logQueue) xQueueSend(logQueue, &log, 0);
}
void bridgePrintln(const char* text) { bridgePrintf("%s\n", text); }
bool bridgeTakeCommand(char* command, size_t size) {
  Command next{}; if (!commandQueue || !xQueueReceive(commandQueue, &next, 0)) return false;
  strlcpy(command, next.text, size); return true;
}
bool bridgePauseRequested() { return pauseRequested.load(); }
void bridgeSetPaused(bool value) { paused.store(value); }

//=================================================
// Update-Freigabe wartet begrenzt auf Ende der BLE-Arbeit, nicht auf die DELTA.
bool prepareUpdate() {
  if (updateActive || restartAt) return false;
  updateActive = true; updateSuccess = false; updateAt = millis();
  statusLed.startUpdate();
  pauseRequested.store(true);
  info("update", "updating");
  const uint32_t started = millis();
  while (!paused.load() && millis() - started < 45000) delay(10);
  if (!paused.load()) {
    endUpdate(false); bridgePrintln("Update abgelehnt: Bluetooth konnte noch nicht pausieren."); return false;
  }
  // Der BLE-Task hat pausiert und deinitialisiert. Erst jetzt Powersave fuer OTA aus.
  if (!setWiFiForBluetooth(false)) {
    endUpdate(false); bridgePrintln("Update abgelehnt: Funkmodus noch nicht freigegeben."); return false;
  }
  return true;
}
void updateProgress(size_t, size_t) { updateAt = millis(); }
void endUpdate(bool success) {
  if (!updateActive) return;
  updateSuccess = success;
  if (success) {
    info("update", "Firmware vollstaendig geschrieben. Neustart."); restartAt = millis() + 1200;
  } else {
    lastUpdateError = Update.errorString();
    if (Update.isRunning()) Update.abort();
    // Zuerst MIN_MODEM wiederherstellen, erst dann den BLE-Task freigeben.
    const bool radioReady = setWiFiForBluetooth(true);
    updateActive = false;
    if (radioReady) pauseRequested.store(false);
    else bridgePrintln("BLE bleibt pausiert: WLAN-Modem-Sleep nicht verfuegbar. RESET anfordern.");
    info("update", "Update fehlgeschlagen: " + lastUpdateError, "ERROR");
    bridgePrintln("Update fehlgeschlagen. Bestehende Firmware laeuft weiter.");
  }
}

void setupNetwork() {
  commandQueue = xQueueCreate(8, sizeof(Command)); logQueue = xQueueCreate(40, sizeof(Log));
  if (!commandQueue || !logQueue) { Serial.println("Netzwerkpuffer fehlen. Neustart erforderlich."); return; }
  setup_wifi();
  if (!ELEGANT_USER[0] || !ELEGANT_PASS[0]) bridgePrintln("OTA / Webseite gesperrt: Benutzer und Passwort in Zugangsdaten.h eintragen.");
  mqttId = String(clientName) + "-" + WiFi.macAddress(); mqttId.replace(":", "");
  socketClient.setTimeout(2);
  mqtt.setServer(mqtt_server, mqtt_port); mqtt.setCallback(mqttCallback);
  mqtt.setKeepAlive(15); mqtt.setSocketTimeout(2); mqtt.setBufferSize(JSON_BUFFER_SIZE + 128);
  lastMqttAttempt = millis() - MQTT_RECONNECT_MS;
}

void pollNetwork() {
  if (!commandQueue || !logQueue) { delay(10); return; }
  // Nach komplettem Schreiben zuerst Offline melden, danach neu starten.
  if (restartAt && static_cast<int32_t>(millis() - restartAt) >= 0) {
    if (mqtt.connected()) {
      JsonDocument doc; identify(doc, "WDOG");
      doc["status"] = "offline"; doc["val"] = "offline"; publish(doc, true); mqtt.disconnect();
    }
    ESP.restart();
  }
  if (updateActive && !updateSuccess && millis() - updateAt > UPDATE_IDLE_MS) endUpdate(false);
  poll_wifi();
  if (WiFi.status() == WL_CONNECTED) {
    if (!servicesStarted && ELEGANT_USER[0] && ELEGANT_PASS[0]) { setup_ota(); setupWeb(); servicesStarted = true; }
    if (servicesStarted) server.handleClient();
    // ArduinoOTA darf eine laufende ElegantOTA-Sitzung nicht uebernehmen.
    if (servicesStarted && !updateActive) poll_ota();
    if (!updateActive && !restartAt) {
      if (!mqtt.connected()) {
        mqttReady = false;
        if (millis() - lastMqttAttempt >= MQTT_RECONNECT_MS) {
          lastMqttAttempt = millis(); connectMqtt();
        }
      } else {
        mqtt.loop();
        if (millis() - lastState >= MQTT_STATE_MS) {
          lastState = millis(); publishState();
        }
        if (millis() - lastAlive >= MQTT_ALIVE_MS) {
          lastAlive = millis(); alive();
        }
      }
    }
    ElegantOTA.loop();
  } else {
    mqttReady = false;
    if (mqtt.connected()) mqtt.disconnect();
  }
  drainLogs();
  delay(2);
}

//=================================================
// Bluetooth-Arbeitstask. Die Queue wird ausschliesslich hier abgearbeitet.
static void bluetoothTask(void*) {
  beginTest();
  for (;;) pollTest();
}

//=================================================
// Einmaliger USB-Start. Danach erfolgt jede Bedienung auch ueber MQTT.
void setup() {
  Serial.begin(115200);
  const uint32_t started = millis();
  while (!Serial && millis() - started < 2000) delay(10);
  setupNetwork();
  if (!statusLed.begin()) bridgePrintln("Status-LED-Task konnte nicht gestartet werden.");
  bridgePrintf("EcoFlow Firmware %s - WLAN / MQTT / OTA\n", v_gen);
  if (xTaskCreatePinnedToCore(bluetoothTask, "EcoFlowBLE", BLE_TASK_STACK, nullptr, 1, nullptr, 1) != pdPASS)
    bridgePrintln("BLE-Arbeitstask konnte nicht gestartet werden. Netzwerk bleibt erreichbar.");
}

void loop() {
  pollNetwork();
  const BridgeState s = bridgeGetState();
  const uint32_t now = millis();
  const bool fresh = s.pdAt && now - s.pdAt <= VALUE_FRESH_MS &&
                     s.acAt && now - s.acAt <= VALUE_FRESH_MS;
  statusLed.update(updateActive, WiFi.status() == WL_CONNECTED, mqttReady, s.connected, fresh);
}
