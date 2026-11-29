# Projektgrundlage – EcoFlow

Stand 29.11.2026 · EcoFlow V1.4.10, PowerStream V0.1.15, Energiefluss V1.18.

Am 29.11.2026 wurde die Kombination aus EcoFlow V1.4.10, PowerStream V0.1.15 und Energiefluss V1.18 an TimiWhos Anlage erfolgreich getestet.

## Ziel und Umfang

Der ESP32-S3-Zero verbindet die vorhandene DELTA 2 Max lokal per BLE mit Node-RED.
Es werden Messwerte gelesen und manuelle Lade-Sollwerte gesetzt. Der vorhandene
230-V-Schaltaktor und die PV-Ueberschussregelung bleiben in Node-RED. Es gibt
keine externen ESP-Schaltausgaenge und keine Regelung direkt auf dem ESP.
PowerStream verwendet NimBLE-Arduino seit V0.1.11. Der damalige Gerätetest
zeigte fortlaufende Leistungs- und Systemdaten. V0.1.14 ergänzt die bestätigte
Moduswahl. Die [Energiefluss-Regelung](../Software/NodeRed/README.md)
verbindet beide Bridges mit Fronius und der PowerDose.

## Projektstandard

- TimiWho-Blockschrift, Hauptkopf mit FUNCTION, ZIEL, PROJEKT, AUTHOR, VERSION,
  UPDATED, BESCHREIBUNG, TECHNISCHE FEATURES, HARDWARE-MAPPING und SCHNITTSTELLE.
- Die zentrale Firmwarekennung steht einmal als `#define v_gen "…"` im
  Hauptsketch. Header haben eigene
  Dateiversionen und unveraenderte Erstellungsdaten.
- Beide Sketches enthalten eine Haupt-INO mit
  MQTT-Logik, eigener BLE-Tab, `multiwifi.ino`, `ota.ino`, `config_active.h` und
  `src/profiles/TimiWho.h`. Separate API-/Konfigurations-Hilfsheader entfallen.
  Die unveraenderten Kryptografie-Hilfsdateien und Lizenzkoepfe bleiben erhalten.
- ArduinoJson 7.4.2 mit `JsonDocument` und `serializeJson`, keine JSON-
  Stringvorlagen. Ein Action-Topic und ein gemeinsames Respond-Topic.
- Stabile Identitaet `ecoflow` und Friendly Name `EcoFlow DELTA 2 Max`.
  ACT/WDOG/INFO/ERROR, HELP, VERSION, chipID, chipIP und RESET.
- ACT-Sammelstatus retained. Periodisches WDOG nicht retained, damit es den
  gespeicherten Mehrwertstatus nicht ersetzt. Online nach Verbindung und LWT
  offline retained. INFO/HELP/Boot nicht retained.
- WDOG alle 60 s, Node-RED-Watchdog 90 s. MQTT-Reconnect meldet keinen falschen
  Neustart. Retained Altwerte heben Offline nicht auf.
- MultiWiFi mit bestaetigter privater WLAN-Liste, DHCP fuer das neue Geraet,
  Broker mqtt-broker.invalid:1883 ohne Anmeldung. Der Funkmodus für BLE und OTA ist im nächsten Abschnitt beschrieben.
- SSID/Kanal, DHCP-Hinweis, echte IP, Netzmaske und Gateway nach Got-IP auch bei
  ausgeschaltetem DEBUG und nach Wiederverbindungen ausgeben.
- Passwortgeschuetztes ElegantOTA unter `/update` parallel zu ArduinoOTA.
- Dokumentation direkt in README, keine README-Backups oder AENDERUNGEN_README.

## Verbindliche Funk-Ausnahme ab V1.4.1

Der am Geraet beobachtete V1.4-Bootloop trat direkt beim BLE-Start auf.
ESP32-S3 mit Core 2.0.17 / IDF 4.4 vertraegt WIFI_PS_NONE beim Aktivieren des
BT-Koexistenzbetriebs nicht zuverlaessig. Deshalb im normalen Betrieb
WIFI_PS_MIN_MODEM verwenden, einschliesslich Startup, BLE-Neustart und
WLAN-Reconnect. Dies betrifft WLAN-Modem-Sleep, nicht CPU-Deep-Sleep.

WIFI_PS_NONE ist nur nach bestaetigter BLE-Pause und bei nicht aktiviertem
BT-Controller fuer den Firmware-Upload erlaubt. Nach einem Uploadfehler zuerst
MIN_MODEM aktivieren und erst dann die BLE-Pause aufheben. Eine wiederholte
WiFi.setSleep(true)-Anforderung kann bei unveraendertem Modus false liefern;
ueber Erfolg entscheidet deshalb das echte esp_wifi_set_ps-Treiberergebnis.

## Geraetespezifische Anpassungen

WLAN, MQTT und Webserver laufen im Arduino-Loop. BLE verwendet einen eigenen
Arbeitstask, damit die vorhandenen wartenden BLE-Aufrufe nicht die gesamte
Fernbedienung blockieren. Nur der BLE-Task greift auf die Geraetesitzung zu.
Queues transportieren Befehle/Diagnosen, eine geschuetzte Struktur die Messwerte.

Vor einem Update wird die BLE-Arbeit pausiert. Ein vor dem Update manuell
beendetes BLE wird nach einem fehlgeschlagenen Update nicht ungefragt neu gestartet.
Bei Erfolg startet der ESP neu und verbindet wie beim normalen Geraetestart.

Das mitgelieferte ElegantOTA ist auf den synchronen ESP32-WebServer
konfiguriert. Die Upload-Freigabe, Authentifizierung aller Daten-Chunks und
vollstaendige Erfolgserkennung wurden fuer diesen Einsatz ergaenzt. Keine
AsyncTCP-/ESPAsyncWebServer-Zusatzinstallation notwendig.

Die neue Firmware benoetigt eine groessere OTA-Apppartition als der BLE-Test.
Daher einmalig per USB auf Minimal SPIFFS mit 1,9 MB je OTA-App umstellen.

Dieses Geraet ist fuer TimiWho vorgesehen. Die Profilwahl erfolgt beim
Build ueber genau eine Include-Zeile in `config_active.h`. Private Werte werden
im Hauptsketch aus der bisherigen `Zugangsdaten.h` gelesen; ohne diese Datei
gelten leere Platzhalter. Eine noch nicht benoetigte Gregor-Produktivvariante
oder dynamische Profilwahl anhand einer SSID wird nicht eingefuehrt.

Die DELTA-Web-Startseite V1.4.5 verwendet das PowerStream-Layout. Die zuletzt
empfangenen Akku-/Gesamtwerte, AC-Werte und der bestaetigte Lade-Sollwert
sind mit unabhaengigem Alter, Live-Status und Diagnose sichtbar. Der Upload
ist verlinkt und die Bedienung erfolgt ueber Node-RED oder MQTT.

## RGB-Status-LED

DELTA ab 1.4.6 und PowerStream ab 0.1.12 verwenden dasselbe
[Blinkmuster](../README.md#rgb-status-led). Die WS2812 des ESP32-S3-Zero
liegt an GPIO 21 und lässt sich bei abweichender Hardware umkonfigurieren.
Grün setzt aktuelle Daten aus beiden Messwertgruppen des jeweiligen Geräts
voraus. Der LED-Task läuft beim ArduinoOTA- und Web-Update eigenständig.
Ab DELTA 1.4.7 und PowerStream 0.1.13 ist RGB als Farbreihenfolge
voreingestellt. `ECOFLOW_STATUS_LED_RGB=0` waehlt GRB.

## Private Dateien

`Zugangsdaten.h` und erzeugte Firmware-BINs enthalten persoenliche Daten und
werden nicht eingecheckt. Der Repository-Stand enthaelt die vollstaendige Logik
und leere, kompilierbare Platzhalter im Hauptsketch. Die vorbereitete private
Datei bleibt separat beim Benutzer.

## Standortprofile

`config_active.h` bindet pro Sketch genau ein Standortprofil ein.
Die Profile enthalten Build-/Upload-Vorgaben, Debug und Netzparameter.
Der MQTT-Broker wird lokal über `MQTT_BROKER_HOST` in `Zugangsdaten.h` konfiguriert.
Firmwareversion, Board, MQTT-Identität, Hostname, Topics und die Bindung des
OTA-Passworts sind in der jeweiligen Haupt-INO definiert. Siehe
[EcoFlow-Dateien](../Software/ESP32_EcoFlow/README.md#dateien-dieses-sketches)
und [PowerStream-Dateien](../Software/ESP32_PowerStream/README.md#dateien-und-nachweis).

## ArduinoJson-Ausnahme ab V1.4.2

Der Benutzer verwendet ArduinoJson 7.4.2. Deshalb wird dieses Projekt an die
native V7-API angepasst, einschliesslich to<JsonObject>() / to<JsonArray>(),
Heap-Dokumenten und Fehlerpruefung. Das ist eine lokale, ausdruecklich durch die
benutzte Bibliothek begruendete Abweichung von der aelteren ArduinoJson-6-
Mastergrundlage. Andere Firmwares und die zentrale Vorlage bleiben unveraendert.
Die bestehenden MQTT-Felder, Datentypen, Befehle und Profilstruktur bleiben gleich.

## Ladeschritte ab V1.4.3

Vom Benutzer festgelegt: manuelle Ladebefehle 200 bis 1200 W in 100-W-Schritten.
Ein gemeinsamer Parser prueft MQTT und die serielle Eingabe. HELP und Testflow
enthalten alle elf Schritte. Die Paketstruktur, Rueckmeldebestaetigung, Grenzen
fuer Protokoll-/Originalwertauswertung und ZURUECK bleiben erhalten.

## AC-Ladetest mit 50-W-Schritten

Der Gerätetest der V1.4.8 hat 50-W-Schritte und 150 W als kleinsten
Lade-Sollwert bestätigt. V1.4.9 akzeptiert manuell 150 bis 1200 W in
50-W-Schritten. Der gemeinsame Parser gilt für MQTT und USB.
Beim Lesen und Wiederherstellen eines Geräte-Sollwerts gilt 150 bis 2400 W,
auch für gelesene Werte außerhalb des manuellen Rasters. Eine passende
Rückmeldung der DELTA bestätigt den Sollwert. Die tatsächliche AC-Aufnahme
wird separat gemessen. Für den Start und das reguläre Ladeende in der späteren Automatik sind 200 W vorgesehen.

## Fehlerkorrektur 26.11.2026

Firmware V1.4.4: lokale konstante Phasen-Arrays werden vor dem Ende von
`fillState()` explizit als String ins JsonDocument kopiert. Ein const-Array darf
in ArduinoJson 7.4.2 nicht irrtuemlich als dauerhafter Literaltext gespeichert
werden. Dazu existiert ein Hosttest der echten Fuellfunktion einschliesslich
Rueckkehr, Stack-Ueberschreibung und JSON-Ruecklesen.

Dashboard UI V1.0.2 / Controller V1.3: START ist bei online erreichbarem ESP und
ohne Update ueber MQTT erlaubt; der BLE-Phasentext und alte AC-Daten sind keine
Voraussetzung fuer diesen Wiederanlauf. Die Firmware prueft ihren Zustand selbst.
Ladebefehle bleiben an aktuelle BLE-/AC-Daten und die bisherigen Freigaben gebunden.
Der UI-Ticker erscheint nicht mehr im MQTT-Werte-Debug. Keine Aenderung an
Publish-Timern, Funk- oder OTA-Logik. Aenderungen bleiben im Dashboard-Testbranch.

## PowerStream mit zweitem ESP

Die DELTA nutzt Arduino-ESP32 2.0.17 mit Bluedroid. PowerStream nutzt auf
seinem eigenen ESP32-S3 NimBLE-Arduino 2.5.1. Beide Bridges haben getrennte
MQTT-Identitäten und Topics. Die Moduswahl der PowerStream-Bridge liefert
Energiefluss die Rückmeldung für **Speicher** und **Versorgung**. Siehe
[PowerStream-Integration](PowerStream_Integration.md) und [Bibliotheken](../Software/Libraries/README.md).
