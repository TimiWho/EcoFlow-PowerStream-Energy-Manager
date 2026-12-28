# ESP32 PowerStream – V0.1.15

**Aktuelle Firmwarekennung (`v_gen`, 28.12.2026):** `V0.1.16_JSON` (zuvor `0.1.15`).

Versionsvereinheitlichung auf `Vx.x.x` bzw. `Vx.x.x_JSON`, Branch `feat/version-standard-20261228`. Nur Kennung und ggf. deren Anzeige geändert; Funktionen, Profile und Upload-Einstellungen unverändert. Nachfolgende Versions-, Build- und Testangaben dokumentieren den bisherigen Funktionsstand; vorhandene BIN-Dateien bleiben unverändert.


Der zweite ESP32-S3 liest die HW51-Telemetrie und wechselt auf ausdrücklichen
MQTT- oder USB-Befehl zwischen `SPEICHER` und `VERSORGUNG`. Scan, GATT und
EcoFlow-Anmeldung laufen lokal. Die Firmware sendet beim Start und Reconnect
Anmelde-, Status- und notwendige ACK-Pakete. Einen Moduswechsel bestätigt die
spätere Gerätetelemetrie. Den Einspeise-Sollwert stellt das Gerät separat ein.

[Energiefluss V1.18](../NodeRed/README.md) verwendet diese Modusbefehle auch
für Zeitprogramm und Übergang in den Speicherbetrieb beim Ausschalten.

## BLE-Bibliothek und Auswahl

PowerStream verwendet seit V0.1.11 [**NimBLE-Arduino 2.5.1**](../Libraries/NimBLE-Arduino-2.5.1.zip) für Scan,
GATT-Verbindung und BLE-Benachrichtigungen. Der Sketch bindet die Bibliothek
ueber `#include <NimBLEDevice.h>` ein. Sie wird beim Kompilieren in die
Firmware eingebaut. Der Upload der fertigen OTA-Datei erfolgt direkt ueber
die Webseite des ESP32-S3.

Mit **Bluedroid** kamen am PowerStream nach der Anmeldung nur sporadisch
vollstaendige Messwertpakete an. Empfangsluecken traten auch bei der
Statusabfrage ohne GATT-Antwort auf. Mit **NimBLE** empfing V0.1.11 in
einer rund fuenfminuetigen Sitzung **289 Leistungs- und 290 Systempakete**.
Die ausgehandelte MTU betrug in beiden Vergleichslaeufen **256** bei
angeforderten **517**. Der fortlaufende Empfang in diesem Geraetetest
ist der Grund fuer die Wahl von NimBLE.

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
Leistungsdaten (bis 15 Sekunden) und Systemdaten (bis 45 Sekunden).

Die WS2812-RGB-LED auf dem ESP32-S3-Zero verwendet GPIO 21. Bei einem
anderen Board lässt sich `ECOFLOW_STATUS_LED_PIN` in der privaten
`Zugangsdaten.h` setzen. Der Wert `-1` deaktiviert die Anzeige.

RGB ist voreingestellt. Bei einer GRB-LED `#define ECOFLOW_STATUS_LED_RGB 0`
in der privaten `Zugangsdaten.h` setzen.

## Vorbereiten und hochladen

1. Diesen gesamten Sketchordner aus dem Branch mit der gewünschten Firmware laden.
2. Die [PowerStream-Beispieldatei](Zugangsdaten.example.h) als
   `Zugangsdaten.h` neben `ESP32_PowerStream.ino` kopieren und wie unter
   [Zugangsdaten](#zugangsdaten) beschrieben befüllen.
3. `ESP32_PowerStream.ino` oeffnen. Geprueft: **Arduino-ESP32 2.0.17**,
   **ArduinoJson 7.4.2** und **NimBLE-Arduino 2.5.1**, Board **ESP32S3 Dev Module**, CPU 160 MHz,
   USB Mode Hardware CDC/JTAG, USB CDC On Boot Enabled, PSRAM Disabled,
   Flash 4 MB, Partition **Minimal SPIFFS / min_spiffs (1,9 MB App mit OTA)**.
   Fuer OTA das bestehende Partitionsschema des zweiten ESP32-S3 verwenden.
4. Den **zweiten ESP** erstmals ueber USB beschreiben. Serieller Monitor:
   **115200 Baud**, fuer Befehle einen Zeilenabschluss verwenden.
5. PowerStream versorgen und EcoFlow-App fuer die BLE-Sitzung schliessen.

Für Build und BIN-Export die [lokale Board- und Upload-Anleitung](../../README.md#esp32-s3-vorbereiten) verwenden.

## Zugangsdaten

- Für BLE `ECOFLOW_USER_ID_WERT` des verknüpften EcoFlow-Kontos und
  `POWERSTREAM_SERIAL_WERT` mit 16 Zeichen beginnend mit `HW51` eintragen.
  `POWERSTREAM_BLE_ADDRESS_WERT` kann leer bleiben. Dann sucht der Sketch
  anhand der Seriennummer. Eine eingetragene BLE-Adresse dient als zusätzlicher Filter.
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

## BLE-Inbetriebnahme

Die Scan-Zuordnung nutzt die 16-stellige `POWERSTREAM_SERIAL_WERT` mit
`HW51`-Präfix und optional `POWERSTREAM_BLE_ADDRESS_WERT`. Die Anmeldung
verwendet `ECOFLOW_USER_ID_WERT` des verknüpften Kontos. Nach `ENDE` kann
`START` die Sitzung neu aufbauen. Auf `ANMELDUNG OK` und danach auf aktuelle
Leistungsdaten und einen gemeldeten Modus achten.

### Erwartetes serielles Protokoll

```text
NimBLE: PowerStream suchen. EcoFlow-App fuer den BLE-Test schliessen.
ZIEL GEFUNDEN: BLE=... | RSSI=... | Verschluesselungstyp=1
BLE-LINK: Adresstyp=... | verbindbare Werbung=ja
VERBUNDEN. BLE-Link steht, GATT-Dienste werden ermittelt ...
GATT NimBLE: MTU=... (angefordert ...) | Schreiben=... | Notifications abonniert
GATT bereit. Anmeldestatus anfordern ...
ANMELDESTATUS: GATT-TX OK.
ANMELDUNG: Anfrage V... wird gesendet ...
ANMELDUNG: GATT-TX OK, warte auf EcoFlow-Antwort ...
ANMELDUNG OK. LESETEST aktiv; keine Leistungs- oder Modusbefehle.
MESSWERT: PV1=... W | PV2=... W | AC=... W | Batterie=... W | BMS-Akku=... % | Modus=...
```

Die Login-Zeile mit „LESETEST“ stammt aus der ursprünglichen Diagnose.
V0.1.14 unterstützt die beiden ausdrücklichen Modusbefehle.

Bis zu drei Scans (3 / 7 / 7 Sekunden). Link-/Suchfehler: neuer Versuch nach
30 Sekunden. `ENDE`, abgelehnte Anmeldung und ein zweiter Anmeldetimeout
bleiben beendet, bis `START` kommt. Ein anderer Verschluesselungstyp als 1 wird angezeigt und
noch nicht unterstuetzt. Die MAC wird aus passenden Herstellerdaten gelernt.

V0.1.1 trennt die Anzeige von BLE-Link, GATT-Diensten und Kontozuordnung.
Wenn `ZIEL GEFUNDEN` erscheint und die Verbindung scheitert, sind `BLE-LINK`
und `BLE-Verbindung fehlgeschlagen` mit `GATT-REG`, `GATT-OPEN` und `DISCONNECT`
die relevanten Zeilen. `-1` steht fuer ein noch nicht gemeldetes Ereignis.
`ADV-Maske` zeigt die fuer dieselbe Adresse beobachteten Werbetypen (Bit 0/1:
verbindbar, Bit 2/3: ohne Verbindungsangebot, Bit 4: Scan-Antwort).

V0.1.2 prueft Notify-Aktivierung, MTU und den vom Treiber gemeldeten Status
jedes BLE-Schreibvorgangs. `GATT-TX OK` bestaetigt die Uebertragung aus Sicht
des Treibers. Erst mit der EcoFlow-Antwort `ANMELDUNG OK` gilt die Sitzung als
angemeldet. Drei Sekunden je GATT-Schreibvorgang, 15 Sekunden fuer die
EcoFlow-Anmeldeantwort nach erfolgreichem Senden. Bei einem Zeitlimit zeigen
`ANMELDUNG RX` und bis zu vier `BLE-RX`-Zeilen Empfang und Dekodierung an.

V0.1.3 fordert MTU 517 an und zeigt die vom Geraet tatsaechlich ausgehandelte
Groesse an. `BLE-NOTIFY` meldet die Laenge einzelner Notifications und, falls
vorhanden, Kopfversion, Laenge und Kopf-CRC. Nach einem fehlerhaften Rahmen
sucht der Decoder erneut nach dem naechsten Kopf. CRC und Anmeldebestaetigung
bleiben erforderlich. Im Geraetetest mit V0.1.2 kamen bei MTU 185 vier
Notifications zu je 182 Byte an, aber kein gueltiger Rahmen.

V0.1.4 erkennt neue Rahmenkoepfe an Notification-Grenzen und verwirft vorher
abgebrochene Rahmen. Der Decoder akzeptiert V19 mit CRC-Trailer bzw. dem
expliziten Endmarker in der Nutzlast. V2/V3-Anmeldeantworten werden weiterhin
an Quelle, Ziel, Kommando, CRC und Rueckgabewert erkannt.
Im HTML-Status stehen `ble_rx_notifications`, `ble_rx_frames`,
`ble_rx_pending_bytes` und `ble_rx_truncated_frames` neben `packets`.
Damit sind BLE-Empfang, Rahmenpruefung und echte Messwerte getrennt sichtbar.
V0.1.4 empfing am eigenen PowerStream die V19-Systemrahmen `0x14/0x04`
und einen Leistungsrahmen `0x14/0x01` mit 9 % BMS-Akkustand, 0 W PV, AC und
Batterieleistung sowie Speicherprioritaet. Nach 90 s ohne weiteren gueltigen
Rahmen startete die Firmware einen Wiederverbindungsversuch. Bei V0.1.4 blieben
der Messwertvergleich mit der App und der stabile Dauerempfang offen.
V0.1.5 wertet daraus verfuegbare Ladegrenzen, Sollwerte sowie den Ladezustand
der Batterieanzeige aus. Empfangen und dekodiert zaehlt als `system_packets`,
wenn zumindest ein unterstuetztes Feld auswertbar ist. Systemwerte bleiben
45 s gueltig. `system_telemetry_valid` und `system_telemetry_age_s` zeigen
diese Frische separat. `battery_display_soc` und `battery_lcd_soc` bleiben
getrennt vom BMS-Wert `battery_soc`. Die Ist-Leistungen und `packets` gehoeren
weiterhin zum Messrahmen `0x14/0x01`. Wenn dieser fehlt, bleiben die
Ist-Leistungen `null`. Für V0.1.5 wurde dazu kein Messwertvergleich dokumentiert.
Vor der Wiederverbindung nach 90 s ohne gueltigen Rahmen zeigt
`BLE-RX-STAND` die Empfangszaehler.

V0.1.6 verwendet bei fehlendem Anmeldestatus zuerst V3. Nach einem Zeitlimit
wird die BLE-Verbindung nach 30 s einmal mit der anderen Anmeldeversion
wieder aufgebaut. Eine ausdruecklich abgelehnte Anmeldung beendet den Versuch.
`ANMELDUNG RX-ZEIT` trennt Notifications vor und seit der Anmeldeanfrage;
`ANMELDUNG RX-REST` zeigt bei erkanntem Rahmenkopf die gepufferte und
erwartete Laenge. Bei V0.1.5 blieben bei einem Start 293 Byte eines unvollstaendigen
Empfangspuffers zurueck. Der Ausloeser am Geraet ist noch nicht bestaetigt.

V0.1.8 prueft nach drei Sekunden ohne Fortsetzung den unvollstaendigen
Empfangsrest auf spaetere gueltige Rahmen. Uebrige Bytes werden verworfen.
`BLE-RX LUECKE` zeigt gepufferte und erwartete Laenge.
`ble_rx_age_s` zeigt das Alter der letzten Notification, auch wenn daraus
kein Messwert dekodierbar war. `BLE-STATUSABFRAGE` zeigt den lokalen Versand
der regulaeren Statusabfrage, Paketzaehler und das Empfangsalter.
Bei V0.1.7 waren am Geraet vier Notifications empfangen, ein Systemrahmen
ausgewertet und 424 Byte im Puffer. Ob in diesem konkreten Rest ein gueltiger
spaeterer Rahmen liegt, ist offen.

V0.1.9 erlaubt Vergleichstests per Klartext auf `powerstream/action` (Retain
aus): `MTU185`, `MTU128` und `MTU517`. Der Befehl baut die BLE-Verbindung neu
auf und behaelt die gewaehlte MTU bei weiteren BLE-Wiederverbindungen im RAM.
`MTU517` stellt die bisherige Anforderung wieder her. Nach einem ESP-Neustart
gilt 517. `ble_mtu_requested` und `ble_mtu_negotiated` stehen im Live-Status.
Je Einstellung rund zwei Minuten beobachten: `packets`,
`system_packets`, `ble_rx_age_s` und neue Unterbrechungen vergleichen.
Die Ursache der Empfangsluecken ist noch offen.

V0.1.10 testete die 30-Sekunden-Statusabfrage per ATT Write Command
(ohne GATT-Antwort). Der Geraetetest zeigte weiterhin sporadische Werte
und unvollstaendige Rahmen. Der protokollierte Lauf mit angeforderter
MTU 517 handelte 256 aus und enthielt ein Systempaket, null Leistungspakete.

V0.1.11 verwendet NimBLE-Arduino fuer Scan, GATT und Notifications. Die
Anmeldung, der Nur-Lesen-Filter fuer ausgehende EcoFlow-Rahmen und der
30-Sekunden-Statusversand arbeiten wie im vorigen Test. Nach dem WLAN-Upload
zuerst mit der Startanforderung MTU 517 testen und die ausgehandelte MTU
notieren. Nach der Anmeldung die Webseite fuenf Minuten beobachten. In
derselben Sitzung sollen `packets` und `system_packets` mehrfach steigen.
Auch gleichbleibende Wattwerte sind gueltig. Anschliessend `ENDE` und
`START` ueber MQTT pruefen. Das OTA-Image enthaelt die Bibliothek bereits.

Seriell: `START`, `ENDE`, `STATUS`, `HELP`/`HILFE`. Messwerte hoechstens alle
fuenf Sekunden; fehlende Felder erscheinen als `--`. Zuerst PV1/PV2, AC, Batterie,
BMS-Ladezustand und Prioritaet mit der App vergleichen. Danach ENDE und START
ueber MQTT sowie beide OTA-Wege praktisch pruefen. ENDE beendet nur BLE.

Geraetetest am 26.11.2026 mit **V1.0.1.228** und **V1.1.4.158 (Wi-Fi)**.
Scan, GATT-Verbindung und `ANMELDUNG OK` sind mit V0.1.3 bestaetigt. Die MTU
betrug 256. Auf den V3-Anmeldestatus folgten eine V3-Anmeldeanfrage und die
bestaetigende V2-Antwort (`0x35/0x86`). Dieser frühe Test erfasste den Anmeldeablauf.

## MQTT und Webstatus

| Einstellung | Wert |
| --- | --- |
| Client / Hostname | `powerstream` / `esp32-powerstream` |
| MQTT-Broker | Eigener Host über `MQTT_BROKER_HOST`, Port 1883 |
| Befehle / Antworten | `powerstream/action` / `powerstream/respond` |
| ACT / WDOG | alle 5 s retained / alle 60 s; Node-RED-Watchdog 90 s |

MQTT-Befehle sind wie im bisherigen Sketch Klartext, z.B. `START` ohne
Anfuehrungszeichen auf `powerstream/action`; Antworten sind JSON.
`HELP` listet START, ENDE, STATUS, HELP, VERSION, chipID, chipIP, RESET, SPEICHER, VERSORGUNG sowie MTU128/185/517.
Retained Befehle werden verworfen. Annahme bestaetigt noch keine BLE-Verbindung.

`http://<ESP-IP>/` zeigt **LETZTE EMPFANGENE WERTE**, den aufklappbaren
LIVE-STATUS und die DIAGNOSE. Sie aktualisieren sich alle drei Sekunden und
sind mit externer Stromversorgung und WLAN ohne seriellen Monitor nutzbar.
`/api/status` liefert den aktuellen Status in `val` und separat
`last_received.power` bzw. `last_received.system` mit `age_s`. Ein letzter
Wert bleibt im RAM ueber eine BLE-Neuverbindung hinweg sichtbar, nach Ablauf
der Frische bzw. Trennung als VERALTET. Nach einem ESP-Neustart beginnt der
Speicher leer. MQTT veroeffentlicht weiterhin nur die Live-Werte bzw. `null`.
`/api/log` liefert die letzten 24 Diagnose- und Messwertzeilen.
Fuer den Lesetest `val.ble_connected`, `val.telemetry_valid` und `val.packets`
beobachten. `START` und `ENDE` koennen per MQTT gesendet werden.
`/update` ist der passwortgeschuetzte HTML-Upload; ArduinoOTA bleibt parallel
verfuegbar. Zugangsdaten stehen privat. Bei Updates pausiert BLE.

Der ACT-Wert `val` trennt `ble_connected`, `ble_phase`, `user_stopped`,
`telemetry_valid` und `telemetry_age_s`. Nach 15 s oder bei Trennung werden
Messwerte `null`; **0 W und 0 % bleiben gueltige Werte**. Fehlende optionale
Felder werden nicht mit alten Werten aufgefuellt.

| Feld | Bedeutung |
| --- | --- |
| `pv1_w`, `pv2_w`, `pv_w` | PV-Eingaenge und Summe, W |
| `battery_w`, `ac_output_w` | Batterie- und AC-Leistung, W |
| `battery_soc`, `battery_type` | BMS-Ladezustand / Batterietyp |
| `load_set_w`, `dynamic_load_w` | gelesene Soll-/Bedarfswerte, W |
| `supply_priority`, `supply_mode` | 0 Stromversorgungsprioritaet, 1 Speicherprioritaet |
| `charge_limit_pct`, `discharge_limit_pct` | Batteriegrenzen, % |
| `inverter_c`, `battery_c`, `chip_c` | Temperaturen, Grad Celsius |
| `packets`, `packet_errors`, `cpu_mhz`, `free_heap`, `wifi_rssi` | Diagnose |
| `read_only`, `supply_write` | Ab V0.1.14 `false` bzw. `true`. Der Schreibpfad gilt für die Moduswahl. |

Referenzwerte werden aus Zehntel-Watt bzw. Zehntel-Grad umgerechnet. Das
Batterievorzeichen ist zunaechst gemaess int32 ausgewertet und muss durch einen
bekannten Lade-/Entladezustand bestaetigt werden, bevor eine Regelung es nutzt.

## Dateien und Nachweis

Der Sketch besteht aus Haupt-INO, `powerstream_ble.ino`, `multiwifi.ino`,
`ota.ino`, `config_active.h` und `src/profiles/TimiWho.h`.
Gemeinsame Identitaet/Topics/OTA-Passwortbindung stehen
in der Haupt-INO. Das Profil enthaelt Build/Upload, Debug und Netzparameter.
Der eigene Codec liegt unter `src`. Bibliotheken behalten ihre Lizenzdateien.

MultiWiFi, OTA, ElegantOTA und PubSubClient sind unveraenderte Kopien der
bestehenden DELTA-Grundlage. Keine autonome Regelschleife und kein neuer WLAN-Ablauf.

Auf dem PC im Repository-Hauptordner (Python 3 und g++ C++17):

```bash
python3 tests/check_powerstream.py
python3 tests/check_powerstream.py --include /pfad/zu/ArduinoJson/src --sanitize
```

Bestanden: echte V19-Referenzpakete, CRC/XOR, Protobuf, fehlerhafte Eingaben,
begrenzte TX-Freigabe für Modusbefehle und echter JSON-Snapshot mit ArduinoJson 7.4.2, auch unter
ASan/UBSan. Konfigurierter S3-Build bestanden. Hosttests ersetzen keine Funk-,
Anmelde- oder Messwertabnahme am eigenen Geraet. Der Anlagentest mit V0.1.15
ist im [Projektnachweis](../../README.md#projektunterlagen-und-nachweis) dokumentiert.

Zum Nachlesen stehen der [HW51-Codec](src/powerstream_protocol.h),
die [Protokoll-Testpakete](../../tests/powerstream_packets.json) und die
[mitgelieferte Protokolllizenz](LICENSE_ha_ef_ble_Apache2.txt) bereit.
[Integrationsdetails](../../docs/PowerStream_Integration.md) und [Energiefluss](../NodeRed/README.md).
