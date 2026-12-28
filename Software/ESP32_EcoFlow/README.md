# ESP32_EcoFlow

**Aktuelle Firmwarekennung (`v_gen`, 28.12.2026):** `V1.4.11_JSON` (zuvor `1.4.10`).

Versionsvereinheitlichung auf `Vx.x.x` bzw. `Vx.x.x_JSON`, Branch `feat/version-standard-20261228`. Nur Kennung und ggf. deren Anzeige geändert; Funktionen, Profile und Upload-Einstellungen unverändert. Nachfolgende Versions-, Build- und Testangaben dokumentieren den bisherigen Funktionsstand; vorhandene BIN-Dateien bleiben unverändert.


Firmware V1.4.10 für ESP32-S3-Zero und DELTA 2 Max. Die Bridge liefert BLE-Messwerte und setzt den AC-Lade-Sollwert für Handbetrieb und [Energiefluss V1.18](../NodeRed/README.md).

Die vollstaendige Projekt-, Build-, Upload- und MQTT-Dokumentation steht in
[README im Repository-Hauptverzeichnis](../../README.md).

## BLE-Bibliothek und Auswahl

Die DELTA 2 Max verwendet **ESP32 BLE Arduino** mit **Bluedroid** aus
**Arduino-ESP32 Core 2.0.17**. Der Sketch bindet sie ueber
`#include <BLEDevice.h>` ein. Die Bibliothek wird mit dem Boardpaket installiert. Die Version aus dem Projekt ist als [Referenzarchiv](../Libraries/README.md) verfügbar.

Diese Kombination ist die erprobte Basis fuer BLE-Anmeldung, Messwerte und
Ladebefehle mit Rueckmeldung. Ein Wechsel auf NimBLE waere eine eigene
Portierung. Dafuer muessen Messwerte, Ladebefehle mit Rueckmeldung,
`ENDE`/`START` und OTA erneut am Geraet geprueft werden.

## Zugangsdaten

Die [Beispieldatei](Zugangsdaten.example.h) als `Zugangsdaten.h` neben
`ESP32_EcoFlow.ino` kopieren und die eigenen Werte eintragen.

- Für BLE sind `ECOFLOW_USER_ID_WERT` des verknüpften EcoFlow-Kontos,
  `ECOFLOW_SERIAL_WERT` mit 16 Zeichen und `ECOFLOW_BLE_ADDRESS_WERT`
  mit der **BLE-Adresse der DELTA** erforderlich.
- `WLAN_SSIDS` und `WLAN_PASSWOERTER` enthalten gleich viele Einträge. SSID und
  Passwort müssen an derselben Position stehen.
- `HTTP_OTA_USER` und `HTTP_OTA_PASS` mit einem eigenen Web-Zugang befüllen.
  `ARDUINO_OTA_PASS` übernimmt in der Vorlage dasselbe Passwort und kann separat gesetzt werden.
- `MQTT_BROKER_HOST` in der lokalen `Zugangsdaten.h` auf die IP oder den
  Hostnamen des eigenen MQTT-Brokers setzen. Trage die Adresse ohne Schema
  und Port und in Anführungszeichen ein. Die Firmware verwendet Port 1883.
  Bei einem Update die vorhandene Datei um dieses Feld ergänzen und
  `mqtt-broker.invalid` aus der Vorlage durch den eigenen Broker ersetzen.

Mit installierten Build-Abhängigkeiten lässt sich der Sketch auch ohne
`Zugangsdaten.h` kompilieren und per USB flashen. Der Build meldet die fehlende
Datei. Die Platzhalter reichen weder für WLAN und MQTT noch für die BLE-Anmeldung.
Ohne befüllten HTTP-Benutzer und HTTP-Passwort starten Weboberfläche und OTA nicht.
Die ausgefüllte `Zugangsdaten.h` bleibt lokal und ist in Git ignoriert.

Zum erfolgreichen Anlagentest mit V1.4.10 siehe den [Projektnachweis](../../README.md#projektunterlagen-und-nachweis).

## BLE vorbereiten

Das Zielgerät einschalten, die EcoFlow-App für den BLE-Test schließen und bei
Bedarf `START` per MQTT oder USB senden. Aktuelle AC- und Akkudaten bestätigen
die angemeldete Sitzung. Die Build-Schritte stehen in der [Haupt-README](../../README.md#esp32-s3-vorbereiten).

## Webstatus und Messwertalter

V1.4.5 verwendet das Layout der PowerStream-Webseite. Unter **Letzte empfangene
Werte** stehen Akku und Gesamtleistung, AC-Leistung und der bestaetigte
Lade-Sollwert mit jeweils eigenem Alter. Die Anzeige wechselt nach 15 Sekunden
oder bei BLE-Trennung auf **VERALTET**. Die Werte bleiben im RAM ueber einen
BLE-Reconnect erhalten. Nach einem ESP-Neustart wartet die Anzeige auf neue
Daten. Live-Status, Diagnose, JSON und Firmware-Upload sind direkt erreichbar.
Die Bedienung erfolgt ueber Node-RED oder MQTT.

## RGB-Status-LED

| Blinkmuster | Bedeutung |
| --- | --- |
| **2× Grün** | WLAN und MQTT verbunden, BLE angemeldet und beide Messwertgruppen aktuell. |
| **1× Weiß** | WLAN und MQTT verbunden, BLE getrennt oder noch nicht angemeldet. Gilt auch nach manuellem ENDE. |
| **1× Gelb** | BLE angemeldet, mindestens eine Messwertgruppe fehlt oder ist veraltet. |
| **1× Rot** | WLAN getrennt. |
| **2× Rot** | WLAN verbunden, MQTT-Broker getrennt. |
| **Blau, langsam blinkend** | Firmware-Update läuft (ArduinoOTA oder Web-Upload). |

Die kurzen Signale wiederholen sich alle 5 Sekunden. Blau leuchtet
abwechselnd 500 ms und pausiert 500 ms. Die Statusanzeige priorisiert
Update, WLAN, MQTT, BLE und Messwertalter in dieser Reihenfolge.

Für **2× Grün** müssen beide Messwertgruppen aktuell sein. Dazu zählen
Akku und Gesamtleistung sowie AC-Leistung (jeweils bis 15 Sekunden).

Die WS2812-RGB-LED auf dem ESP32-S3-Zero verwendet GPIO 21. Bei einem
anderen Board lässt sich `ECOFLOW_STATUS_LED_PIN` in der privaten
`Zugangsdaten.h` setzen. Der Wert `-1` deaktiviert die Anzeige.

RGB ist voreingestellt. Bei einer GRB-LED `#define ECOFLOW_STATUS_LED_RGB 0`
in der privaten `Zugangsdaten.h` setzen.

## Dateien dieses Sketches

- `ESP32_EcoFlow.ino`: Version/Board, gemeinsame Einstellungen und MQTT-/Weblogik.
- `ecoflow_ble.ino`: Bluetooth-Anmeldung, Messwerte und Ladebefehle.
- `multiwifi.ino`: WiFiMulti und WLAN/BLE-Koexistenz.
- `ota.ino`: ArduinoOTA.
- `config_active.h`: genau ein `src/profiles/TimiWho.h` auswaehlen.
- `src/profiles/TimiWho.h`: standortabhaengige Build/Upload-/Debug-Vorgaben,
  sowie IP-Daten. Gemeinsame Kennung, Hostname, Topics und OTA-Passwortbindung
  stehen in der Haupt-INO, unabhaengig von der Standortauswahl.

Die alten `Testprogramm.*`, `Netzwerk.*`, `Netzwerkprofil.h`, `Konfiguration.h`
und Zugangsdaten-Hilfsheader gehoeren nicht mehr zum Sketch. Bei manueller
Dateikopie diese alten Dateien entfernen, damit keine doppelten Definitionen
entstehen. Die Vendor-Dateien von ElegantOTA sowie `src/crypto` und `src/mqtt`
bleiben zusammen. [ArduinoJson 7.4.2](../Libraries/ArduinoJson-7.4.2.zip) installieren. Die Firmware nutzt die ArduinoJson-7-API.

**Minimal SPIFFS (1.9MB APP with OTA/128KB SPIFFS)** verwenden.
V1.4.1 korrigiert den V1.4-Bootloop: WLAN-Modem-Sleep bleibt beim gemeinsamen
Funkbetrieb aktiv und wird erst fuer OTA nach BLE-Ende deaktiviert.

Für Build und BIN-Export die [lokale Board- und Upload-Anleitung](../../README.md#esp32-s3-vorbereiten) verwenden.

V1.4.3 akzeptiert LADE200 bis LADE1200 in 100-W-Schritten ueber MQTT und
USB/PuTTY. Dieser Stand enthielt elf Schritte.

Der Gerätetest von V1.4.8 bestätigte 50-W-Schritte und 150 W als kleinsten
Lade-Sollwert. Ab V1.4.9 sind 150 bis 1200 W in 50-W-Schritten möglich.
200 W dienen als Referenz und sind für den Start und das reguläre Ende des
automatischen Ladevorgangs in Energiefluss vorgesehen.

V1.4.4 kopiert den BLE-Phasentext vor Verlassen des lokalen Snapshot-Zustands
in das JsonDocument. Das behebt den mit ArduinoJson 7.4.2 nachgewiesenen
Lebensdauerfehler (ungueltiges UTF-8 / beschaedigte Phasenmeldung). Mit den
bisherigen Board-, Partitions- und privaten Zugangsdaten neu kompilieren und
hochladen. UI V1.0.2 / Controller V1.3 gehörte zur damaligen Diagnose.
