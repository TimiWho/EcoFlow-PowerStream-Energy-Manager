# Lokale Pruefungen

- `python3 tests/check_lade.py` kompiliert den tatsaechlichen gemeinsamen
  Ladebefehl-Parser und prueft alle 22 Testwerte, ungueltige Bereiche/Formate und
  Ueberlauf-Eingaben; kein BLE-Schreibzugriff am echten Geraet.
- `node tests/check_parser.cjs` prueft die wirklich importierten Function-Texte
  aus dem Node-RED-JSON, Retain-/Watchdog-Verhalten, echte Nullwerte, INFO/HELP,
  falsche Geraete/Topics, eindeutige IDs, Verdrahtung und die 22 manuellen Ladebuttons.
- `bash tests/check_radio.sh` kompiliert die tatsaechliche `multiwifi.ino`
  mit Host-Stubs und prueft Funkmodus bei Start, Reconnect, aktivem BT, OTA,
  Treiberfehlern und bereits gesetztem Modus. Kein echter Funk-/Controller-Test.
- `bash tests/check_ota.sh` kompiliert die tatsaechliche synchrone
  `Software/ESP32_EcoFlow/ElegantOTA.cpp` mit kleinen Host-Stubs und prueft
  Authentifizierung, Update-Freigabe, geschuetzte Upload-Chunks, leere/
  abgebrochene Uploads, Erfolg und Wiederholung.

Voraussetzungen sind Node.js sowie g++ mit C++17. Die OTA-Pruefung schreibt
keinen echten ESP-Flash. Flash-Validierung, BLE/WLAN-Koexistenz, echte
Verbindungsabbrueche und beide Upload-Wege sind erst am Geraet nachweisbar.
Die erfolgreichen ESP32-S3-Builds und der aktuelle Anlagentest sind im
[Projektnachweis](../README.md#projektunterlagen-und-nachweis) dokumentiert.

## Dashboard und Snapshot-Lebensdauer

Die Dashboard-Tests verwenden den [historischen EcoFlow-Import](../Software/NodeRed/Archiv/EcoFlow_Dashboard2_V1_0_3_Import.json).
`check_parser.cjs` liest den [früheren MQTT-Parser-Import](../Software/NodeRed/Archiv/EcoFlow_MQTT_V1_4_Import.json).
Beide Dateien liegen im lokalen Archiv. Der aktuelle
[Energiefluss-Import](../Software/NodeRed/README.md) hat eine eigene Regelung.

- `node tests/check_dashboard.cjs`: Controller und UI-Freigaben einschliesslich
  START ohne frischen BLE-Status, strenger Ladefreigabe, Offline/Retain und
  MQTT-Debug-Filter fuer den UI-Takt. Keine zusaetzlichen npm-Pakete noetig.
- `node tests/check_dashboard_mqtt.cjs`: echter lokaler MQTT-Broker und Node-RED;
  optionale Testabhaengigkeiten sind im Skript genannt. Keine Verbindung zur
  Anlage. Reproduziert Invalid JSON string und prueft den Buffer-Empfang sowie
  START-Freigabe und UI-Takt ohne Debug-/Befehlsflut.
- `python3 tests/check_snapshot_lifetime.py --include /pfad/zu/ArduinoJson/src`:
  kompiliert die echte `fillState()`-Funktion mit ArduinoJson **7.4.2**.
  Alternativ ein Verzeichnis mit dem offiziellen Standalone-Header angeben.
  Die alte Firmware scheitert am Nachweis der eigenen String-Kopie; die neue
  bleibt nach Funktionsrueckkehr und Stack-Ueberschreibung stabil. Auch 0-Werte,
  Gueltigkeit und JSON-Ruecklesen werden geprueft. Optional `--sanitize` fuer
  Address-/UndefinedBehaviorSanitizer. In Umgebungen mit ptrace muss gegebenenfalls
  `ASAN_OPTIONS=detect_leaks=0` gesetzt werden; der Adress-/UB-Test bleibt aktiv.

Dieser Hosttest ersetzt den Arduino-String durch `std::string`, beides kopierende
Stringadapter in ArduinoJson. Der ESP32-S3-Build und ein Geraetetest pruefen den
Arduino-Zielpfad. Keine BIN ohne die eigene private Konfiguration auf die Anlage laden.

## PowerStream-Lesetest

Diese Skripte laufen auf dem PC im Repository-Hauptordner, nicht auf dem ESP.
Sie laden keine Firmware auf ein Geraet. Fuer Python-/C++-Tests werden Python 3
und g++ mit C++17 benoetigt; fuer die .cjs-Tests zusaetzlich Node.js.

```bash
python3 tests/check_powerstream.py
```

Dieser Test verwendet den HW51-Codec, aufgezeichnete V19-Pakete aus
ha-ef-ble und fehlerhafte Eingaben. Er prüft CRC/XOR, Protobuf, Längengrenzen,
Nullwerte, signierte Werte und die begrenzte TX-Freigabe für die Moduswahl.

Mit der installierten ArduinoJson-7.4.2-Bibliothek auch den echten JSON-Snapshot
pruefen (Pfad an den eigenen Bibliotheksordner anpassen):

```bash
python3 tests/check_powerstream.py --include /pfad/zu/ArduinoJson/src
```

Optional `--sanitize` fuer Address-/UBSan. Der Snapshot-Test ersetzt nur den
Arduino-String durch den ebenfalls kopierenden std::string-Adapter. Er prueft
eigene String-Kopie, 0 W/0 %, negative Batterieleistung, fehlende Werte,
Messwertalter und Offline. Funkverbindung, Anmeldung und reale Werte werden
anschliessend am eigenen PowerStream geprueft.

`check_lade.py`, `check_parser.cjs` und die bisherigen Radio-/OTA-Tests
beziehen sich weiterhin auf DELTA bzw. die vorhandene Basis. Sie werden fuer
PowerStream nicht einfach umbenannt und als neuer Geraetetest ausgegeben.
