/*
 * Private Konfiguration - EcoFlow DELTA 2 Max
 * --------------------------------------------------------------------------
 * Diese Vorlage als Zugangsdaten.h neben ESP32_EcoFlow.ino kopieren.
 * Die ausgefuellte Datei bleibt lokal und wird von Git ignoriert.
 *
 * WLAN: SSID und zugehoeriges Passwort an derselben Listenposition angeben.
 *       Beide Listen muessen gleich viele Eintraege haben.
 * OTA: Benutzer und eigenes Passwort fuer Weboberflaeche und HTTP-Upload.
 *      ArduinoOTA verwendet hier das HTTP-Passwort. Bei Bedarf separat setzen.
 * BLE: Benutzer-ID des verknuepften EcoFlow-Kontos, 16-stellige Seriennummer
 *      der DELTA und ihre BLE-Adresse, z. B. im Format aa:bb:cc:dd:ee:ff.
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
#define ECOFLOW_SERIAL_WERT ""
#define ECOFLOW_BLE_ADDRESS_WERT ""
