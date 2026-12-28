# EcoFlow-PowerStream-Energy-Manager

**Aktuelle Firmwarekennungen (`v_gen`, 28.12.2026):**

- [`ESP32_EcoFlow.ino`](Software/ESP32_EcoFlow/ESP32_EcoFlow.ino): `1.4.10` → `V1.4.11_JSON`
- [`ESP32_PowerStream.ino`](Software/ESP32_PowerStream/ESP32_PowerStream.ino): `0.1.15` → `V0.1.16_JSON`

Versionsvereinheitlichung auf `Vx.x.x` bzw. `Vx.x.x_JSON`, Branch `feat/version-standard-20261228`. Nur Kennung und ggf. deren Anzeige geändert; Funktionen, Profile und Upload-Einstellungen unverändert. Nachfolgende Versions-, Build- und Testangaben dokumentieren den bisherigen Funktionsstand; vorhandene BIN-Dateien bleiben unverändert.


Zwei ESP32-S3-Zero verbinden **EcoFlow DELTA 2 Max** und **PowerStream HW51** lokal per Bluetooth Low Energy mit MQTT. Die Seite **Energiefluss** in Node-RED nutzt Fronius-Messwerte, steuert die PowerDose am AC-Eingang der DELTA und schaltet den PowerStream zwischen Speicher- und Versorgungspriorität um.

![Energiefluss mit EcoFlow DELTA 2 Max, PowerStream HW51, zwei ESP32-S3 und Node-RED](docs/assets/EcoFlow-PowerStream-Titelbild.webp)

[Dashboard am Desktop und Mobiltelefon](Software/NodeRed/README.md#dashboard-bilder)

[Grafische Übersicht](docs/Uebersicht.md) · [Node-RED](Software/NodeRed/README.md) · [Bibliotheken](Software/Libraries/README.md)

> [!NOTE]
> Dieses Projekt ist für Entwicklung und Tests vorgesehen. Die Nutzung erfolgt auf eigene Verantwortung.

## Aktueller Stand

| Komponente | Stand | Aufgabe |
| --- | --- | --- |
| [ESP32 EcoFlow](Software/ESP32_EcoFlow/README.md) | **V1.4.10** | Liest Akku- und AC-Daten der DELTA 2 Max und setzt den AC-Lade-Sollwert auf 150–1.200 W in 50-W-Schritten. |
| [ESP32 PowerStream](Software/ESP32_PowerStream/README.md) | **V0.1.15** | Liest HW51-Telemetrie und schaltet per `SPEICHER` oder `VERSORGUNG` die Priorität um. Der Einspeise-Sollwert wird am Gerät separat eingestellt. |
| PowerDose SSR2 | **V1.4.0_JSON** | Schaltet die AC-Versorgung der DELTA und meldet ihre tatsächliche Stellung zurück. |
| [Node-RED Energiefluss](Software/NodeRed/README.md) | **V1.18** | Verknüpft Fronius, EcoFlow, PowerStream und PowerDose mit Zeitprogramm, PV-Automatik, Handbetrieb und Simulation. |

## ESP32-S3 vorbereiten

1. Im **Boardverwalter** `esp32` von Espressif Systems in Version **2.0.17** installieren. Das installierte Boardpaket ist Voraussetzung für beide Sketches.
2. Über **Sketch → Bibliothek einbinden → ZIP-Bibliothek hinzufügen** [ArduinoJson 7.4.2](Software/Libraries/ArduinoJson-7.4.2.zip) installieren. Für den PowerStream-Sketch zusätzlich [NimBLE-Arduino 2.5.1](Software/Libraries/NimBLE-Arduino-2.5.1.zip) installieren. [ZIPs, Herkunft und Prüfsummen](Software/Libraries/README.md)
3. Jeweils den **gesamten Sketchordner** öffnen. Die passende Vorlage für [DELTA 2 Max](Software/ESP32_EcoFlow/Zugangsdaten.example.h) oder [PowerStream](Software/ESP32_PowerStream/Zugangsdaten.example.h) neben die Haupt-INO als `Zugangsdaten.h` kopieren und befüllen. Die Broker-Adresse in jeder lokalen `Zugangsdaten.h` unter `MQTT_BROKER_HOST` hinterlegen. Das Standortprofil in `config_active.h` prüfen. Jede Bridge hat eine eigene MQTT-Identität und eigene Gerätezuordnung.
4. Beide ESPs beim ersten Mal per USB mit ihrer jeweiligen Firmware flashen. Der serielle Monitor verwendet **115200 Baud** und einen Zeilenabschluss für Befehle.

| Arduino-IDE-Einstellung | Projektwert |
| --- | --- |
| Board | `ESP32S3 Dev Module` |
| USB | Hardware CDC/JTAG, CDC beim Start aktiviert |
| Flash / Partition | 4 MB, **Minimal SPIFFS** (1,9 MB App mit OTA, 128 KB SPIFFS) |
| PSRAM / CPU | PSRAM aus, 160 MHz im Betrieb |

Beim Update von EcoFlow bis V1.4.9 oder PowerStream bis V0.1.14 die bestehende
`Zugangsdaten.h` pro Sketch um `MQTT_BROKER_HOST` ergänzen. Dafür die bisherige
Broker-IP oder den Hostnamen ohne Port verwenden. Nach dem Flashen beider
ESPs den MQTT-Status prüfen und den Energiefluss-Import V1.18 verwenden.

WiFi, WebServer, ArduinoOTA und Bluedroid kommen aus dem Boardpaket. PubSubClient und die angepasste synchrone ElegantOTA-Version werden aus den Sketchordnern kompiliert. Die jeweils nötigen Protokoll- und Kryptografiebausteine liegen ebenfalls beim Sketch.

## BLE einrichten und prüfen

| Zielgerät | BLE-Bibliothek | Angaben in der privaten `Zugangsdaten.h` |
| --- | --- | --- |
| **DELTA 2 Max** | **ESP32 BLE Arduino / Bluedroid** aus Core **2.0.17**, eingebunden über `BLEDevice.h`. | `ECOFLOW_USER_ID_WERT`, `ECOFLOW_SERIAL_WERT` (16 Zeichen), `ECOFLOW_BLE_ADDRESS_WERT`. |
| **PowerStream HW51** | **NimBLE-Arduino 2.5.1**, eingebunden über `NimBLEDevice.h`. | `ECOFLOW_USER_ID_WERT`, `POWERSTREAM_SERIAL_WERT` (16 Zeichen, beginnt mit `HW51`), optional `POWERSTREAM_BLE_ADDRESS_WERT`. Ohne Adressfilter findet der Sketch das Gerät anhand der Seriennummer in den BLE-Herstellerdaten. |

1. Die Benutzer-ID des mit dem jeweiligen Gerät verknüpften EcoFlow-Kontos verwenden. Die vollständigen Angaben stehen in [Zugangsdaten für DELTA](Software/ESP32_EcoFlow/README.md#zugangsdaten) und [Zugangsdaten für PowerStream](Software/ESP32_PowerStream/README.md#zugangsdaten). Die ausgefüllten Dateien bleiben lokal.
2. Zielgerät einschalten und die EcoFlow-App für den BLE-Test schließen. Die Bridges scannen selbst nach ihrem Gerät. Für die Einrichtung wird keine Bluetooth-Kopplung im Betriebssystem benötigt.
3. Im seriellen Monitor oder per MQTT `STATUS` abrufen. Nach manuellem `ENDE` mit `START` erneut verbinden. Nach Scan und GATT-Verbindung folgt die EcoFlow-Anmeldung. Erst danach sind aktuelle Telemetrie und bestätigte Befehle verfügbar.
4. Die Verbindung getrennt prüfen. Bei der DELTA auf frische AC-/Akkudaten und den bestätigten Lade-Sollwert achten. Beim PowerStream auf `ble_connected`, `telemetry_valid` und den gemeldeten Modus achten. Die Status-LED unterscheidet BLE-Verbindung und Messwertalter.

## Node-RED in Betrieb nehmen

Den [Import V1.18](Software/NodeRed/Flow_Energiefluss_Zentrale_Steuerung_V1_18_Import.json) in **FlowFuse Dashboard 2** mit dem BigTimer-Knoten verwenden. Die [Anleitung für Energiefluss](Software/NodeRed/README.md) beschreibt Broker-Zuordnung, Fronius-Link, Übergabe der PowerDose, Bedienung und Abschaltlogik.

Unter RedMatic ist die Seite über `/addons/red/dashboard/energiefluss` erreichbar. Im Normalbetrieb lädt die DELTA mit dem verfügbaren PV-Überschuss. Die Automatik verwendet 50 W Reserve, hält den Sollwert zwischen 0 und 100 W Einspeisung und erhöht erst nach zwei passenden Fronius-Messungen. Bei Netzbezug regelt sie wieder herunter.

## MQTT, Diagnose und Updates

| Gerät | Befehlstopic | Rückmeldung |
| --- | --- | --- |
| DELTA-Bridge | `ecoflow/action` | `ecoflow/respond` |
| PowerStream-Bridge | `powerstream/action` | `powerstream/respond` |
| PowerDose SSR2 | `ssr2/action` | `ssr2/respond` |
| Boiler | Bestehende Boiler-Steuerung | `boiler2TimiWho/respond` |

Befehle als Klartext und ohne Retain senden. Die ESPs melden JSON-Status mit getrenntem MQTT-, BLE- und Messwertzustand. Die [MQTT-Referenz](docs/MQTT.md) beschreibt Befehle, Rückmeldungen und Diagnose.

### RGB-Status-LED

Die Anzeige priorisiert Update, WLAN, MQTT, BLE und Messwertalter. **2× Grün** steht für aktuelle Daten, **1× Weiß** für fehlendes BLE, **1× Gelb** für fehlende oder veraltete Messwerte, **1× Rot** für getrenntes WLAN und **2× Rot** für getrenntes MQTT. Langsam blinkendes **Blau** zeigt das Update. GPIO 21, Farbfolge und Abschalten der Anzeige sind in den Firmware-READMEs beschrieben.

### Firmware aktualisieren

Nach der USB-Erstinstallation ist ein Upload der passenden Sketch-App-BIN per **ElegantOTA** unter `http://<ESP-IP>/update` oder per **ArduinoOTA** möglich. Bei einem Partitionswechsel wieder per USB flashen. Die Firmware pausiert BLE vor dem Schreiben. Im normalen WLAN/BLE-Betrieb bleibt `WIFI_PS_MIN_MODEM` aktiv. Die Arduino IDE erzeugt die App-BIN über **Sketch → Kompilierte Binärdatei exportieren**. Die Datei muss zum jeweiligen Sketch und Partitionsschema passen.

## Projektunterlagen und Nachweis

- [Projektgrundlage](docs/Projektgrundlage.md), [PowerStream-Integration](docs/PowerStream_Integration.md), [historische EcoFlow-Diagnoseseite](docs/EcoFlow_Dashboard2_Test.md)
- [Lokale Tests](tests/README.md) und [Bildmaterial](docs/assets/README.md)

Die 50-W-Ladeschritte und 150 W Mindest-Sollwert wurden an der TimiWho-DELTA bestätigt. Für den PowerStream sind Build und Protokolltests dokumentiert. Energiefluss V1.16 wurde mit simulierten Messwerten und im Dashboard geprüft. Am 29.11.2026 wurde die Kombination aus EcoFlow V1.4.10, PowerStream V0.1.15 und Energiefluss V1.18 an TimiWhos Anlage erfolgreich getestet.

## Quellen und Lizenzen

Die eigenen Codebestandteile von **TimiWho** stehen unter der
[MIT-Lizenz](LICENSE). Mitgelieferte Bibliotheken und übernommene Codebestandteile
behalten ihre jeweiligen Lizenz- und Urheberrechtshinweise.

- [Eigenständige ZIP-Bibliotheken und Prüfsummen](Software/Libraries/README.md).
- Eingebundene Bestandteile der DELTA-Bridge mit ihren Lizenzdateien für [ElegantOTA](Software/ESP32_EcoFlow/LICENSE_ElegantOTA.txt), [bledash](Software/ESP32_EcoFlow/LICENSE_bledash_MIT.txt), [micro-ecc](Software/ESP32_EcoFlow/src/crypto/LICENSE.txt) und [PubSubClient](Software/ESP32_EcoFlow/src/mqtt/LICENSE.txt).
- [Protokollhinweise zur PowerStream-Bridge](docs/PowerStream_Integration.md) und [mitgelieferte Protokolllizenz](Software/ESP32_PowerStream/LICENSE_ha_ef_ble_Apache2.txt).
