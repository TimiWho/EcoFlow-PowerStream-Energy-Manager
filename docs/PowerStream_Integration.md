# PowerStream-Integration

Stand 29.11.2026 · PowerStream V0.1.15 mit bestätigter Moduswahl. Scan, GATT-Verbindung und Anmeldung am eigenen Gerät wurden in den früheren Lesetests bestätigt. V0.1.4 hat Systemrahmen 0x14/0x04
und einen gueltigen Leistungsrahmen 0x14/0x01 ausgewertet. Dieser meldete 9 %
BMS-Akkustand, 0 W Ist-Leistungen und Speicherprioritaet. Messwertvergleich
und Langzeittest stehen aus. Mit NimBLE kamen in rund fuenf Minuten
289 Leistungs- und 290 Systempakete an.
Ausgangspunkt: gemergter DELTA-Stand V1.4.4 auf master
(31d6e5782a900c7e6940bedd75b4926941dd1edc).

## Festgelegter Aufbau

Der Benutzer hat fuer PowerStream einen zweiten ESP32-S3 ausgewaehlt.
Beide Controller sind ESP32-S3; sie erhalten getrennte Firmware und Identitaeten.

| Aufgabe | Geraet | Verbindung |
| --- | --- | --- |
| DELTA 2 Max | bisheriger ESP32-S3-Zero | eigene BLE-Sitzung zur DELTA |
| PowerStream | zweiter ESP32-S3 | eigene BLE-Sitzung zum PowerStream |
| Bedienung | Node-RED / TimiWho_Home | beide ESPs ueber WLAN und MQTT |

DELTA und PowerStream sind getrennte Bluetooth-Geraete. Mehrere BLE-Verbindungen
an einem ESP sind grundsaetzlich moeglich; fuer diese erste Integration bleiben
die Sitzungen auf den beiden ausgewaehlten ESPs getrennt.

## Bestaetigte Geraeteangaben

- PowerStream HW51; Seriennummer vom Benutzer bestaetigt, nur privat gespeichert.
- Hauptfirmware **V1.0.1.228**, WLAN-Firmware **V1.1.4.158**.
- BLE-Adresse wird aus Herstellerdaten mit exakt passender Seriennummer gelernt.
- Zweiter Controller ist ebenfalls ESP32-S3. Build geprueft mit Core 2.0.17,
  4-MB-Profil ohne PSRAM, nativer USB-CDC und Partition `min_spiffs` (1,9 MB App).
  Die tatsaechliche Flashgroesse des verwendeten Boards bleibt zu kontrollieren.

WLAN, Broker, OTA-Zugang und EcoFlow-Benutzer-ID koennen aus der bisherigen
privaten Konfiguration uebernommen werden, sofern beide EcoFlow-Geraete
demselben Konto gehoeren. Seriennummer und BLE-Zieladresse muessen zum
PowerStream gehoeren. Private Angaben bleiben in seiner eigenen Zugangsdaten.h
und werden nicht in Git eingecheckt. Die DELTA-Konfiguration bleibt unveraendert.

## Umsetzung in vier Schritten

Schritte 1 und 2 wurden am eigenen Gerät geprüft. Die Moduswahl aus Schritt 3 ist seit V0.1.14 implementiert. Den erfolgreichen Anlagentest mit V0.1.15 beschreibt der [Projektnachweis](../README.md#projektunterlagen-und-nachweis).

1. **Finden und anmelden.** Gezielter BLE-Scan, Zielidentitaet und Dienste
   kontrollieren, PowerStream-Anmeldung pruefen. App fuer den BLE-Test schliessen.
   Keine Energie-/Prioritaets-/Leistungsbefehle in diesem ersten Test.
2. **Status lesen.** PV-, AC- und Batterie-Leistung sowie den gemeldeten
   Versorgungsmodus auswerten. Einheiten und Vorzeichen mit der App vergleichen.
   Unbekannte Werte bleiben null; 0 W ist ein gueltiger Wert. Verbindung,
   ESP-Erreichbarkeit und Messwertaktualitaet getrennt melden.
3. **Modus steuern.** Die Firmware nimmt `SPEICHER` und `VERSORGUNG` an.
   Die echte Geräterückmeldung bestätigt den neuen Modus. Die Einspeiseleistung
   wird am Gerät separat eingestellt.
4. **Dashboard ergaenzen.** Die eigene Seite **PowerStream Test** verwendet
   das Layout der DELTA-Testseite. Sie zeigt Erreichbarkeit, Bluetooth,
   Messwerte mit Datenalter, Diagnose und eingeklappte Hilfe.

Die EcoFlow-Modi bezeichnen Prioritaeten: Speicherprioritaet bevorzugt das Laden
der verbundenen Batterie und verhindert deren Entladung zum Mikro-Wechselrichter.
Stromversorgungsprioritaet bevorzugt den Hausverbrauch. Der reale Leistungsfluss
haengt unter anderem von PV-Angebot, Bedarf und Batteriegrenzen ab.
Eine Modusumschaltung allein ist kein garantierter Lade- oder Entlade-Wattwert.

## Historische Node-RED-Testseite importieren

Für den aktuellen Anlagenbetrieb siehe [Energiefluss V1.18](../Software/NodeRed/README.md).

1. In Node-RED [PowerStream_Dashboard2_V1_0_3_Import.json](../Software/NodeRed/Archiv/PowerStream_Dashboard2_V1_0_3_Import.json)
   importieren. Benoetigt wird FlowFuse Dashboard 2.
2. Auf der Seite **PowerStream Test** die vorhandene Dashboard-Basis
   **TimiWho_Home** und das vorhandene dunkle Theme kontrollieren. Die
   Referenzen entsprechen dem DELTA-Import.
3. Broker und Topics pruefen, dann deployen. Voreingestellt sind
   `mqtt-broker.invalid:1883`, `powerstream/respond` und `powerstream/action`.
4. Die Seite im TimiWho_Home-Menue oeffnen. Unter RedMatic ist sie ueber
   `/addons/red/dashboard/powerstream-test` erreichbar.

Der Flow aktualisiert die Anzeige sekundenweise. Die Zeit seit dem letzten
MQTT-Paket fliesst in das Alter ein. Leistungsdaten gelten bis 15 Sekunden
als frisch, Systemdaten bis 45 Sekunden. Auch 0 W ist ein gueltiger Wert.
Ein MQTT-LWT oder 90 Sekunden ohne neues Lebenszeichen markieren den ESP
als offline. Befehle werden nur per Klick gesendet. **IP ABFRAGEN** sendet
`CHIPIP`. Der ESP meldet die IP als INFO mit `sensor: "chipIP"`. Sobald
diese Antwort ankommt, zeigt der Flow die IP und den Firmware-Upload-Link.

## Vorgesehener Projektstandard

- Eigenstaendiger Ordner [Software/ESP32_PowerStream](../Software/ESP32_PowerStream/)
  enthält den eigenständigen PowerStream-Sketch.
  Kein zweiter Sketch in der DELTA-Mappe.
- Eigene Clientkennung/Hostname powerstream / esp32-powerstream.
- Topics powerstream/action und powerstream/respond.
  Kennung, Hostname, Topics und OTA-Passwortbindung liegen je Sketch zentral
  in der Haupt-INO und gelten fuer alle seine Standortprofile. In `TimiWho.h`
  bleiben Build/Upload, Debug, Broker und IP-Daten.
  Der PowerStream-Sketch erhaelt seine eigene Identitaet; diese bleibt beim
  Standortwechsel ebenso gleich wie die EcoFlow-Identitaet im DELTA-Sketch.
- Broker mqtt-broker.invalid:1883 ohne Anmeldung; ACT/WDOG/INFO/ERROR mit device powerstream.
- Eigene LWT-Erreichbarkeit, 60-s-WDOG und 90-s-Node-RED-Watchdog.
- Lade-/Entladefluss und BLE gueltig nur bei frischen Geraetedaten.
- Die Bridge wiederholt beim ESP-Start oder Reconnect keine Modusbefehle. Ein Deploy des Energiefluss-Reglers fordert den Zustand AUS und Speicher an.
- WLAN/MQTT/OTA bleiben fuer Diagnose und Wiederanlauf erreichbar.
- Bisherige MultiWiFi-/OTA-Grundlage und ArduinoJson 7.4.2 weiterverwenden;
  HW51-Type-1-Rahmen mit NimBLE-Arduino 2.5.1 und Core 2.0.17. Andere Verschluesselungstypen
  werden diagnostiziert und bleiben in dieser ersten Fassung gesperrt.


## Manuelle Moduswahl ab V0.1.14

`powerstream/action` unterstützt die Befehle `SPEICHER` und `VERSORGUNG`.
Die Firmware akzeptiert den Modusbefehl erst in einer verbundenen BLE-Sitzung
mit frischer Modus-Telemetrie. Die spätere PowerStream-Telemetrie bestätigt den
Wechsel. Ein bereits aktiver Modus erzeugt keinen weiteren BLE-Schreibvorgang.
Die Option `supply_write` in der MQTT-Meldung signalisiert die Unterstützung.
Die Einspeiseleistung und der Zeitplan sind in diesem Schritt separat.

## Protokoll und geprüfter Stand

Der [HW51-Codec](../Software/ESP32_PowerStream/src/powerstream_protocol.h),
die [Referenzpakete](../tests/powerstream_packets.json) und
der [PowerStream-Hosttest](../tests/check_powerstream.py) stehen lokal im Repository.
Hosttests pruefen den echten Codec gegen aufgezeichnete Referenzpakete,
fehlerhafte Eingaben, die begrenzte TX-Freigabe sowie den JSON-Snapshot mit
ArduinoJson 7.4.2 (auch ASan/UBSan). Der konfigurierte S3-Build ist bestanden.
Die HTML-Statusseite zeigt die letzten empfangenen Werte mit getrenntem Alter
fuer Leistungs- und Systemrahmen. Frische MQTT-Werte bleiben separat.

Der vollständige Messwertvergleich mit der App und der Wiederanlauf sind
eigene Prüfpunkte. Der erfolgreiche Anlagentest bezieht sich auf die
aktuelle Kombination mit V0.1.15 und Energiefluss V1.18.
