/**
   @autor    TimiWho
   @version  1.1
   @created  25.11.2026
   @updated  25.11.2026 | BLE/WLAN-Koexistenz in Core 2.0.17; Powersave nur bei OTA aus
*/

static WiFiMulti wifiMulti;
static bool wifiWasConnected = false;
static uint32_t lastWiFiAttempt = 0;
static std::atomic<bool> wifiGotIP(false);

//=================================================
// IDF 4.4 / Core 2.0.17 braucht MIN_MODEM bei gemeinsamem WLAN/BLE-Betrieb.
// WIFI_PS_NONE ist erst bei abgeschaltetem BT-Controller freigegeben.
// setSleep() liefert auch bei unveraendertem Modus false. Deshalb wird das echte
// Treiberergebnis geprueft und die Arduino-interne Einstellung mitgefuehrt.
bool setWiFiForBluetooth(bool bluetoothAllowed) {
  if (!bluetoothAllowed && esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED)
    return false;
  const wifi_ps_type_t mode = bluetoothAllowed ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE;
  WiFi.setSleep(bluetoothAllowed);
  return esp_wifi_set_ps(mode) == ESP_OK;
}

//=================================================
// WLAN vorbereiten. Das Bluetooth-Programm darf auch ohne WLAN starten.
void setup_wifi() {
  WiFi.onEvent([](WiFiEvent_t event) { if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) wifiGotIP.store(true); });
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(LanHost);
  WiFi.setAutoReconnect(true);
#ifdef fixIP
  WiFi.config(IPAddress(IPEsp), IPAddress(IPGat), IPAddress(IPSub));
#endif
  if (!setWiFiForBluetooth(true)) bridgePrintln("WLAN-Modem-Sleep noch nicht gesetzt. BLE-Start prueft erneut.");
  for (size_t n = 0; n < ssid_count; ++n) wifiMulti.addAP(ak_ssid[n], ak_pass[n]);
  lastWiFiAttempt = millis() - WIFI_RETRY_MS;
}

//=================================================
// Timer statt Wiederverbindungsschleife. WiFiMulti selbst kann beim Scannen warten.
void poll_wifi() {
  if (WiFi.status() != WL_CONNECTED && millis() - lastWiFiAttempt >= WIFI_RETRY_MS) {
    lastWiFiAttempt = millis();
    wifiMulti.run(1000);
  }
  const bool connected = WiFi.status() == WL_CONNECTED;
  const bool gotIP = wifiGotIP.exchange(false);
  if (connected && (!wifiWasConnected || gotIP)) {
    // Ein Reconnect darf waehrend BLE niemals WIFI_PS_NONE setzen.
    if (!bridgePauseRequested()) setWiFiForBluetooth(true);
    bridgePrintf("connected with %s, channel %d\n", WiFi.SSID().c_str(), WiFi.channel());
#ifndef fixIP
    bridgePrintln("dhcp client start...");
#endif
    bridgePrintf("ip:%s,mask:%s,gw:%s\n", WiFi.localIP().toString().c_str(),
                 WiFi.subnetMask().toString().c_str(), WiFi.gatewayIP().toString().c_str());
    bridgePrintf("Webseite: http://%s/ | Upload: http://%s/update\n",
                 WiFi.localIP().toString().c_str(), WiFi.localIP().toString().c_str());
  }
  if (!connected && wifiWasConnected) bridgePrintln("WLAN getrennt. Wiederverbindung wird versucht.");
  wifiWasConnected = connected;
}
