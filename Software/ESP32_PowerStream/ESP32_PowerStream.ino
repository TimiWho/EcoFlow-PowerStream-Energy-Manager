/*
████████╗██╗███╗   ███╗██╗██╗    ██╗██╗  ██╗ ██████╗
╚══██╔══╝██║████╗ ████║██║██║    ██║██║  ██║██╔═══██╗
   ██║   ██║██╔████╔██║██║██║ █╗ ██║███████║██║   ██║
   ██║   ██║██║╚██╔╝██║██║██║███╗██║██╔══██║██║   ██║
   ██║   ██║██║ ╚═╝ ██║██║╚███╔███╔╝██║  ██║╚██████╔╝
   ╚═╝   ╚═╝╚═╝     ╚═╝╚═╝ ╚══╝╚══╝ ╚═╝  ╚═╝ ╚═════╝
 ===================================================================================
 ===================================================================================
  FUNCTION: PowerStream HW51 - lokale BLE-Telemetrie und manuelle Moduswahl
  ZIEL:     Finden, anmelden, Messwerte vergleichen; WLAN / MQTT / OTA erreichbar.
 ===================================================================================
 * PROJEKT:     PowerStream ESP32-S3 / eigener ESP neben DELTA 2 Max
 * AUTHOR:      TimiWho
 * VERSION:     zentrale Kennung v_gen unter diesem Kopf
 * UPDATED:     27.11.2026
 ===================================================================================
 * BESCHREIBUNG:
 * Gezielter Scan nach privater HW51-Seriennummer. AES-CBC Type 1 mit MD5(SN)
 * und MD5(umgekehrter SN), Kontozuordnung und Lesen der Inverter-Heartbeats.
 * TECHNISCHE FEATURES:
 * 1. NimBLE-Arduino 2.5.1: Anmeldung, Status-Wake-up, ACK und Moduswahl.
 *    SPEICHER / VERSORGUNG nur auf Befehl, mit Telemetrie-Bestaetigung.
 *    Leistungs-, Helligkeits- und Batteriegrenzen-Befehle bleiben gesperrt.
 * 2. Eigene MQTT-Identitaet; 5-s-ACT, 60-s-WDOG, retained LWT.
 *    BLE-Zustand und Datenalter separat; echte 0-Werte und fehlende Werte trennen.
 * 3. START/ENDE ueber MQTT und Serial; WLAN / ArduinoOTA / HTML-Upload bleiben.
 *    Netzwerk-/Update-Basis aus dem bestaetigten DELTA-S3-Sketch uebernommen.
 * HARDWARE-MAPPING
 * ---------------------------------------------------------------------------------
 * Native USB | Serial 115200 / Versorgung | keine externen GPIO-Schaltausgaenge
 * GPIO21     | WS2812 Status-LED bei ESP32-S3-Zero
 * DESIGN / SCHNITTSTELLE
 * ---------------------------------------------------------------------------------
 * powerstream/action  -> START, ENDE, STATUS, HELP/HILFE, VERSION, chipID/IP, RESET.
 * Modus: SPEICHER / VERSORGUNG. powerstream/respond -> ACT, WDOG, INFO, ERROR.
 * Type-1-Protokoll, V2/V3/V19; Protobuf inverter_heartbeat 0x35/0x14/0x01.
 * Build-/Hostpruefungen ersetzen nicht die Abnahme an der echten PowerStream.
 ===================================================================================
 */

//=================================================
// Version - genau eine Firmwarekennung fuer Start, MQTT und Dokumentation
#define v_gen "V0.1.16_JSON"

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
#include <NimBLEDevice.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <freertos/message_buffer.h>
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
#include <mbedtls/md5.h>
#include <mbedtls/aes.h>
#include "src/powerstream_protocol.h"

//=================================================
// Private Angaben einschliesslich MQTT-Broker aus Zugangsdaten.h lesen.
// Ohne private Datei ist der GitHub-Stand kompilierbar, aber nicht konfiguriert.
#if __has_include("Zugangsdaten.h")
  #include "Zugangsdaten.h"
  #ifndef MQTT_BROKER_HOST
    #error "MQTT_BROKER_HOST in Zugangsdaten.h setzen (IP oder Hostname ohne Port)."
  #endif
  #pragma message("PowerStream: private Zugangsdaten geladen")
#else
  #define WLAN_SSIDS {"WLAN_EINTRAGEN"}
  #define WLAN_PASSWOERTER {"WLAN_PASSWORT_EINTRAGEN"}
  #define HTTP_OTA_USER "admin"
  #define HTTP_OTA_PASS ""
  #define ARDUINO_OTA_PASS HTTP_OTA_PASS
  #define MQTT_BROKER_HOST "mqtt-broker.invalid"
  #define ECOFLOW_USER_ID_WERT ""
  #define POWERSTREAM_SERIAL_WERT ""
  #define POWERSTREAM_BLE_ADDRESS_WERT ""
  #pragma message("PowerStream: Zugangsdaten.h fehlt; keine Anmeldung / kein OTA")
#endif

//=================================================
// Fehlende PowerStream-Zielangaben nicht aus einer alten DELTA-Privatdatei ableiten.
#ifndef POWERSTREAM_SERIAL_WERT
  #define POWERSTREAM_SERIAL_WERT ""
#endif
#ifndef POWERSTREAM_BLE_ADDRESS_WERT
  #define POWERSTREAM_BLE_ADDRESS_WERT ""
#endif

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
const char clientName[] = "powerstream";
const char LanHost[] = "esp32-powerstream";
const char subscrAction[] = "powerstream/action";
const char subscrRespond[] = "powerstream/respond";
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
const char FRIENDLY_NAME[] = "EcoFlow PowerStream";

//=================================================
// Hardware und private BLE-Anmeldung
// Keine Relais, Taster oder externen GPIOs. Nur native USB, BLE und WLAN.
const char POWERSTREAM_USER_ID[] = ECOFLOW_USER_ID_WERT;
const char POWERSTREAM_SERIAL[] = POWERSTREAM_SERIAL_WERT;
const char POWERSTREAM_BLE_ADDRESS[] = POWERSTREAM_BLE_ADDRESS_WERT;

//=================================================
// Zeitparameter, Puffer und Taskgroesse
const uint32_t WIFI_RETRY_MS = 10000UL;
const uint32_t MQTT_RECONNECT_MS = 5000UL;
const uint32_t MQTT_ALIVE_MS = 60000UL;   // Node-RED-Watchdog: 90 s.
const uint32_t MQTT_STATE_MS = 5000UL;
const uint32_t BLE_RETRY_MS = 30000UL;
const uint32_t VALUE_FRESH_MS = 15000UL;
const uint32_t SYSTEM_VALUE_FRESH_MS = 45000UL;
const uint32_t UPDATE_IDLE_MS = 60000UL;
const size_t JSON_BUFFER_SIZE = 2048;
const uint32_t BLE_TASK_STACK = 16384;

//=================================================
// Gemeinsamer Zustand und Funktionsdeklarationen statt separater API-Header
struct BridgeState {
  char phase[32] = "Start";
  bool connected = false;
  bool userStopped = false;
  ps::Heartbeat heartbeat;
  ps::SystemHeartbeat systemHeartbeat;
  uint32_t telemetryAt = 0, packets = 0, errors = 0;
  uint32_t systemAt = 0, systemPackets = 0;
  unsigned rxNotifications = 0, rxFrames = 0, rxPending = 0, rxTruncated = 0;
  uint32_t lastNotificationAt = 0;
  uint16_t mtuRequested = 517, mtuNegotiated = 0;
  int encryptionType = -1;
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
uint16_t mtuFromCommand(const String& command) {
  if (command == "MTU128") return 128;
  if (command == "MTU185") return 185;
  if (command == "MTU517") return 517;
  return 0;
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
void fillReadings(JsonObject v, const BridgeState& s, bool valid, bool systemValid);
void fillState(JsonDocument& doc);
void fillLastReadings(JsonDocument& doc);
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
BridgeState state;
BridgeState lastReadings;  // RAM-Snapshot nur fuer den Browser.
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

// Dieselben Einheiten fuer Live-Status und den letzten empfangenen Messstand.
void fillReadings(JsonObject v, const BridgeState& s, bool valid, bool systemValid) {
  if (systemValid && s.systemHeartbeat.displaySoc >= 0) v["battery_display_soc"] = s.systemHeartbeat.displaySoc;
  else v["battery_display_soc"] = nullptr;
  if (systemValid && s.systemHeartbeat.lcdSoc >= 0) v["battery_lcd_soc"] = s.systemHeartbeat.lcdSoc;
  else v["battery_lcd_soc"] = nullptr;
  auto scaled = [&](const char* key, unsigned field, double divisor, bool sign) {
    if (valid && s.heartbeat.present[field]) {
      const double raw = sign ? double(ps::signed32(s.heartbeat.field[field])) : double(s.heartbeat.field[field]);
      v[key] = raw/divisor;
    } else v[key] = nullptr;
  };
  scaled("pv1_w",19,10,true); scaled("pv2_w",24,10,true);
  if (valid && s.heartbeat.present[19] && s.heartbeat.present[24])
    v["pv_w"] = (ps::signed32(s.heartbeat.field[19])+ps::signed32(s.heartbeat.field[24]))/10.0;
  else v["pv_w"] = nullptr;
  scaled("battery_w",29,10,true); scaled("ac_output_w",38,10,true);
  if (valid && s.heartbeat.present[31] && s.heartbeat.field[31] <= 100) v["battery_soc"] = s.heartbeat.field[31];
  else v["battery_soc"] = nullptr;
  scaled("battery_type",42,1,false);
  auto systemFallback = [&](const char* key, unsigned field, uint32_t systemValue, double divisor) {
    if (valid && s.heartbeat.present[field]) scaled(key,field,divisor,false);
    else if (systemValid && systemValue != ps::SystemHeartbeat::missing) v[key] = systemValue/divisor;
    else v[key] = nullptr;
  };
  systemFallback("load_set_w",48,s.systemHeartbeat.permanentWatts,10);
  systemFallback("dynamic_load_w",49,s.systemHeartbeat.dynamicWatts,10);
  if (valid && s.heartbeat.present[50] && s.heartbeat.field[50] <= 1) {
    v["supply_priority"] = s.heartbeat.field[50];
    v["supply_mode"] = s.heartbeat.field[50] ? "Speicherprioritaet" : "Stromversorgungsprioritaet";
  } else { v["supply_priority"] = nullptr; v["supply_mode"] = nullptr; }
  systemFallback("charge_limit_pct",52,s.systemHeartbeat.upperLimit,1);
  systemFallback("discharge_limit_pct",51,s.systemHeartbeat.lowerLimit,1);
  scaled("inverter_c",39,10,true); scaled("battery_c",30,10,true);
}

// Millis-Differenzen bleiben auch beim Zaehlerueberlauf korrekt.
void fillState(JsonDocument& doc) {
  const BridgeState s = bridgeGetState();
  const uint32_t now = millis();
  const bool valid = s.connected && s.telemetryAt && now-s.telemetryAt <= VALUE_FRESH_MS;
  const bool systemValid = s.connected && s.systemAt && now-s.systemAt <= SYSTEM_VALUE_FRESH_MS;
  identify(doc, "ACT"); doc["sensor"] = "powerstream_hw51"; doc["version"] = v_gen;
  JsonObject v = doc["val"].to<JsonObject>();
  v["ble_connected"] = s.connected; v["ble_phase"] = String(s.phase);
  v["user_stopped"] = s.userStopped; v["telemetry_valid"] = valid;
  if (s.telemetryAt) v["telemetry_age_s"] = (now-s.telemetryAt)/1000; else v["telemetry_age_s"] = nullptr;
  v["system_telemetry_valid"] = systemValid;
  if (s.systemAt) v["system_telemetry_age_s"] = (now-s.systemAt)/1000; else v["system_telemetry_age_s"] = nullptr;
  if (s.encryptionType >= 0) v["encryption_type"] = s.encryptionType; else v["encryption_type"] = nullptr;
  fillReadings(v, s, valid, systemValid);
  v["chip_c"] = s.temperature; v["cpu_mhz"] = s.cpuMHz;
  v["packets"] = s.packets; v["system_packets"] = s.systemPackets; v["packet_errors"] = s.errors;
  v["ble_rx_notifications"] = s.rxNotifications; v["ble_rx_frames"] = s.rxFrames;
  v["ble_rx_pending_bytes"] = s.rxPending; v["ble_rx_truncated_frames"] = s.rxTruncated;
  if (s.rxNotifications && s.lastNotificationAt) v["ble_rx_age_s"] = (now-s.lastNotificationAt)/1000;
  else v["ble_rx_age_s"] = nullptr;
  v["ble_mtu_requested"] = s.mtuRequested;
  if (s.mtuNegotiated) v["ble_mtu_negotiated"] = s.mtuNegotiated;
  else v["ble_mtu_negotiated"] = nullptr;
  v["uptime_s"] = now/1000; v["free_heap"] = ESP.getFreeHeap();
  v["wifi_rssi"] = WiFi.RSSI(); v["update_active"] = updateActive;
  v["read_only"] = false;
  v["supply_write"] = true;
}
void fillLastReadings(JsonDocument& doc) {
  BridgeState last;
  portENTER_CRITICAL(&stateMux); last = lastReadings; portEXIT_CRITICAL(&stateMux);
  const uint32_t now = millis();
  JsonObject history = doc["last_received"].to<JsonObject>();
  if (last.telemetryAt) {
    JsonObject power = history["power"].to<JsonObject>();
    power["age_s"] = (now-last.telemetryAt)/1000;
    fillReadings(power, last, true, false);
  } else history["power"] = nullptr;
  if (last.systemAt) {
    JsonObject system = history["system"].to<JsonObject>();
    system["age_s"] = (now-last.systemAt)/1000;
    fillReadings(system, last, false, true);
  } else history["system"] = nullptr;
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
    for (const char* c : {"START", "ENDE", "STATUS", "HELP", "VERSION", "chipID", "chipIP", "RESET", "SPEICHER", "VERSORGUNG", "MTU128", "MTU185", "MTU517"}) list.add(c);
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
  if (command != "START" && command != "ENDE" && command != "SPEICHER"
      && command != "VERSORGUNG" && !mtuFromCommand(command)) {
    info("command", "Unbekannter Befehl. HELP zeigt die erlaubten Befehle.", "ERROR");
    return;
  }
  Command queued{}; command.toCharArray(queued.text, sizeof(queued.text));
  if (!xQueueSend(commandQueue, &queued, 0)) info("command", "Befehlswarteschlange voll.", "ERROR");
  else info("command", "ANGENOMMEN: " + command); // Annahme bestaetigt noch keine BLE-Verbindung.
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
<title>PowerStream ESP</title>
<style>
body{background:#171b20;color:#edf2f7;font:17px system-ui;max-width:820px;margin:30px auto;padding:16px}
a{color:#72cfa5}pre{white-space:pre-wrap;overflow-wrap:anywhere;background:#252c34;padding:16px;border-radius:12px}
h1{font-size:23px}h2{font-size:18px}details{margin:16px 0}small{color:#f2c987}
</style>
<h1>POWERSTREAM · ESP32-S3 · LESETEST</h1>
<p><a href="/update">FIRMWARE HOCHLADEN</a> · <a href="/api/status">JSON-STATUS</a></p>
<p id="status">Lade Status …</p>
<h2>LETZTE EMPFANGENE WERTE</h2>
<small>Bei einer BLE-Unterbrechung bleiben diese Werte mit ihrem Alter sichtbar.</small>
<pre id="history">Warte auf Messwerte …</pre>
<details><summary>LIVE-STATUS</summary><pre id="s"></pre></details>
<details><summary>DIAGNOSE</summary><pre id="l"></pre></details>
<script>
const fields = {
  pv1_w: ['PV 1', 'W'], pv2_w: ['PV 2', 'W'], pv_w: ['PV gesamt', 'W'],
  ac_output_w: ['AC-Ausgang', 'W'], battery_w: ['Batterieleistung', 'W'],
  battery_soc: ['BMS-Akku', '%'], battery_display_soc: ['Anzeige-Akku', '%'],
  battery_lcd_soc: ['LCD-Akku', '%'], supply_mode: ['Modus', ''],
  load_set_w: ['Leistungs-Sollwert', 'W'], dynamic_load_w: ['Dynamischer Sollwert', 'W'],
  charge_limit_pct: ['Ladegrenze', '%'], discharge_limit_pct: ['Entladegrenze', '%']
};
const byId = id => document.getElementById(id);
const format = new Intl.NumberFormat('de-AT', {maximumFractionDigits: 2});
function displayGroup(title, values, fresh) {
  if (!values) return title + ': noch keine Werte empfangen';
  const lines = [title + ' · ' + (fresh ? 'AKTUELL' : 'VERALTET') + ' · vor ' + values.age_s + ' s'];
  for (const [key, [label, unit]] of Object.entries(fields)) {
    const value = values[key];
    if (value == null) continue;
    lines.push(label + ': ' + (typeof value === 'number' ? format.format(value) : value) + (unit ? ' ' + unit : ''));
  }
  return lines.join('\n');
}
async function refresh() {
  try {
    const reply = await fetch('/api/status', {cache: 'no-store'});
    if (!reply.ok) throw Error(reply.status);
    const data = await reply.json();
    const v = data.val;
    const last = data.last_received;
    byId('status').textContent = 'BLE: ' + v.ble_phase + ' · Firmware ' + data.version;
    byId('history').textContent = [displayGroup('Leistung', last.power, v.telemetry_valid),
      displayGroup('System', last.system, v.system_telemetry_valid)].join('\n\n');
    byId('s').textContent = JSON.stringify(v, null, 2);
  } catch (e) {
    byId('status').textContent = 'ESP nicht erreichbar. Angezeigte Werte sind veraltet.';
    byId('history').textContent = byId('history').textContent.replaceAll('AKTUELL', 'VERALTET');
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
    if (!strncmp(log.text, "MESSWERT", 8)
        || !strncmp(log.text, "SCAN", 4) || !strncmp(log.text, "ESP32:", 6)
        || !strncmp(log.text, "Empfang aktiv", 13) || !log.text[0]) continue;
    const bool error = strstr(log.text, "ZEITLIMIT") || strstr(log.text, "fehlgeschlagen")
        || strstr(log.text, "abgelehnt") || strstr(log.text, "ABGELEHNT")
        || strstr(log.text, "nicht gefunden") || strstr(log.text, "fehlt")
        || strstr(log.text, "fehlen") || strstr(log.text, "uebergelaufen")
        || strstr(log.text, "konnte nicht")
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
  if (next.telemetryAt && next.telemetryAt != lastReadings.telemetryAt) {
    lastReadings.heartbeat = next.heartbeat;
    lastReadings.telemetryAt = next.telemetryAt;
  }
  if (next.systemAt && next.systemAt != lastReadings.systemAt) {
    lastReadings.systemHeartbeat = next.systemHeartbeat;
    lastReadings.systemAt = next.systemAt;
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
  bridgePrintf("PowerStream %s - BLE / Moduswahl / MQTT / OTA\n", v_gen);
  if (xTaskCreatePinnedToCore(bluetoothTask, "PowerStreamBLE", BLE_TASK_STACK, nullptr, 1, nullptr, 1) != pdPASS)
    bridgePrintln("BLE-Arbeitstask konnte nicht gestartet werden. Netzwerk bleibt erreichbar.");
}

void loop() {
  pollNetwork();
  const BridgeState s = bridgeGetState();
  const uint32_t now = millis();
  const bool fresh = s.telemetryAt && now - s.telemetryAt <= VALUE_FRESH_MS &&
                     s.systemAt && now - s.systemAt <= SYSTEM_VALUE_FRESH_MS;
  statusLed.update(updateActive, WiFi.status() == WL_CONNECTED, mqttReady, s.connected, fresh);
}
