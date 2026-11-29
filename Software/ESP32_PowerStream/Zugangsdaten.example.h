/*
 * Private Konfiguration - EcoFlow PowerStream HW51
 * --------------------------------------------------------------------------
 * Diese Vorlage als Zugangsdaten.h neben ESP32_PowerStream.ino kopieren.
 * Die ausgefuellte Datei bleibt lokal und wird von Git ignoriert.
 *
 * WLAN: SSID und zugehoeriges Passwort an derselben Listenposition angeben.
 *       Beide Listen muessen gleich viele Eintraege haben.
 * OTA: Benutzer und eigenes Passwort fuer Weboberflaeche und HTTP-Upload.
 *      ArduinoOTA verwendet hier das HTTP-Passwort. Bei Bedarf separat setzen.
 * BLE: Benutzer-ID des verknuepften EcoFlow-Kontos und die 16-stellige
 *      PowerStream-Seriennummer mit Praefix HW51 eintragen.
 *      Die BLE-Adresse ist optional. Leer lassen, um per Seriennummer zu suchen.
 * MQTT: IP oder Hostname des eigenen Brokers in MQTT_BROKER_HOST
 *       eintragen. Der Sketch verbindet sich ueber Port 1883.
 * --------------------------------------------------------------------------
 */
#pragma once

#define WLAN_SSIDS {""}
#define WLAN_PASSWOERTER {""}

#define HTTP_OTA_USER "admin"
#define HTTP_OTA_PASS ""
#define ARDUINO_OTA_PASS HTTP_OTA_PASS

#define MQTT_BROKER_HOST "mqtt-broker.invalid"

#define ECOFLOW_USER_ID_WERT ""
#define POWERSTREAM_SERIAL_WERT ""
#define POWERSTREAM_BLE_ADDRESS_WERT ""
