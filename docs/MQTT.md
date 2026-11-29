# MQTT-Vertrag

Stand 29.11.2026 · EcoFlow V1.4.10 und PowerStream V0.1.15. Trage den eigenen Broker in der lokalen Firmware-Konfiguration und in Node-RED ein. Die Vorlage verwendet `mqtt-broker.invalid:1883` als Platzhalter.
Die aktive [Energiefluss-Steuerung V1.18](../Software/NodeRed/README.md) dokumentiert die Zuordnung für PowerDose und Boiler.

## Topics und Identitaet

- `ecoflow/action` empfaengt Klartextbefehle ohne Retain.
- `ecoflow/respond` liefert alle Rueckmeldungen als JSON.
- `device` ist immer `ecoflow`, `label` immer der Friendly Name.
- MQTT-Client-ID kombiniert die neutrale Kennung mit der WLAN-MAC.
  Die Anwendung verwendet fuer die Zuordnung `device` und das Originaltopic.

Ein gespeicherter, beim Subscribe erneut zugestellter Retain-Befehl wird nicht
ausgefuehrt. Dazu wurde PubSubClient 2.8 um das im Callback lesbare
`messageRetained`-Flag erweitert. Eine live veroeffentlichte Nachricht kann vom
Broker mit geloeschtem Retain-Bit zugestellt werden; Befehle deshalb stets ohne
Retain veroeffentlichen und alte gespeicherte Befehle loeschen.

## Pakete

| type | Inhalt | Retain |
| --- | --- | --- |
| ACT | Sammel-Snapshot unter `val`, Messwertalter und Gueltigkeit | ja |
| WDOG online | ESP-Lebenszeichen, `val` und `status` online | beim Connect ja, periodisch nein |
| WDOG offline | LWT bzw. geplantes Ausschalten vor RESET/Update-Neustart | ja |
| INFO boot | Einmal pro echtem ESP-Start, `status` und `val` reboot | nein |
| INFO | HELP/Version/IP, angenommener Befehl und echte DELTA-Bestaetigung | nein |
| ERROR | Ungueltiger Befehl, abgelehnter Befehl oder Zeitlimit | nein |

```json
{"type":"WDOG","label":"EcoFlow DELTA 2 Max","device":"ecoflow","status":"online","val":"online"}
```

Auszug eines ACT-Pakets, weitere Felder siehe Tabelle:

```json
{
  "type":"ACT",
  "label":"EcoFlow DELTA 2 Max",
  "device":"ecoflow",
  "status":"online",
  "sensor":"delta2max",
  "version":"1.4.10",
  "val":{
    "ble_connected":true,
    "ble_phase":"Verbunden",
    "pd_valid":true,
    "ac_valid":true,
    "soc":6,
    "input_w":0,
    "output_w":0,
    "ac_input_w":0,
    "ac_output_w":0,
    "charge_limit_w":400,
    "pending_charge_w":null
  }
}
```

## ACT-Felder unter val

| Feld | Typ / Einheit | Bedeutung |
| --- | --- | --- |
| `ble_connected` | bool | BLE authentifiziert und noch verbunden. |
| `ble_phase` | Text | Suche, Anmeldung, verbunden, manuell beendet etc. |
| `user_stopped` | bool | Manuelles ENDE sperrt automatische Wiederverbindung. |
| `pd_valid` / `ac_valid` | bool | Zugehoerige Messung vorhanden, BLE verbunden und Alter hoechstens 15 s. |
| `soc` | Zahl, % | Akku-Ladestand. |
| `input_w` / `output_w` | Zahl, W | Gesamte Ein-/Ausgangsleistung aus PD-Heartbeat. |
| `ac_input_w` / `ac_output_w` | Zahl, W | AC-Leistung aus Wechselrichter-Heartbeat. |
| `charge_limit_w` | Zahl, W | Vom Geraet gemeldeter Lade-Sollwert. |
| `original_charge_w` | Zahl, W | Beim Beginn dieser BLE-Sitzung gelesener Sollwert. |
| `pending_charge_w` | Zahl oder null | Angeforderter, noch unbestaetigter Sollwert. |
| `pd_age_s` / `ac_age_s` | Zahl oder null, s | Alter der echten BLE-Messung, nicht des MQTT-Pakets. |
| `chip_c` | Zahl, °C | Interner ESP-Chipsensor. |
| `cpu_mhz` | Zahl, MHz | Aktuelle CPU-Frequenz. |
| `packets` / `packet_errors` | Zahl | BLE-Sitzungszaehler. |
| `uptime_s` | Zahl, s | ESP-Laufzeit seit Start. |
| `free_heap` | Zahl, Byte | Aktuell freier Laufzeit-Heap. |
| `wifi_rssi` | Zahl, dBm | WLAN-Signal. |
| `update_active` | bool | Update-Sitzung aktiv. |

Unbekannte Messwerte sind `null`. Ein alter letzter Messwert kann weiterhin im
Snapshot stehen, hat aber `pd_valid=false` bzw. `ac_valid=false`. 0 W und 0 %
sind echte Werte und duerfen nicht als fehlend verworfen werden.

**ESP online bedeutet nicht automatisch BLE verbunden oder Messwert aktuell.**
Bei allen Steuerentscheidungen `ble_connected`, passendes `*_valid` und die
Erreichbarkeit des ESP gemeinsam beruecksichtigen. Nach MQTT-Reconnect bleiben
die BLE-Messzeiten erhalten, ein Cache wird nicht kuenstlich verjuengt.

## Ladeschritte der EcoFlow-Firmware

Ab V1.4.9 sind `LADE150` bis `LADE1200` in 50-W-Schritten über MQTT und USB möglich.
`LADE250` ist ein 50-W-Zwischenschritt, `LADE150` der bestätigte Mindestwert.
`LADE100`, `LADE175`, `LADE1300`, `LADE800W`, Vorzeichen und Dezimalwerte werden abgewiesen.
Für einen Befehl braucht es eine erfolgreiche BLE-Anmeldung, einen bekannten
Originalwert und einen freien Befehlsplatz. `ZURUECK` kann den gelesenen
Originalwert von 150 bis 2400 W auch außerhalb des manuellen Rasters wiederherstellen.

## Befehlsrueckmeldung

Die erste INFO `ANGENOMMEN` bedeutet nur, dass ein Befehl in die lokale Queue
uebernommen wurde. `LADEBEFEHL GESENDET` bedeutet nur die BLE-Uebertragung.
Erst `BESTAETIGT: DELTA meldet Lade-Sollwert …` bestaetigt den konfigurierten
Sollwert aus dem spaeteren Wechselrichter-Heartbeat. Die reale AC-Aufnahme kann
zum Beispiel wegen fehlender 230-V-Versorgung abweichen.

Bei der DELTA bleibt der gesetzte Sollwert gespeichert. ESP-Neustart, ENDE oder
Verbindungsabbruch stellen ihn nicht automatisch zurueck. `ZURUECK` bezieht sich
auf den Beginn der laufenden Sitzung, nicht auf einen frueheren ESP-Start.

## PowerStream und Energiefluss

`powerstream/action` nimmt unter anderem `SPEICHER`, `VERSORGUNG`, `START`,
`ENDE` und `STATUS` an. `powerstream/respond` meldet `device: "powerstream"`
und unter `val` BLE-Verbindung, Telemetriealter, AC-Abgabe sowie Modus und
Schreibunterstützung. Der **gemeldete Modus** bestätigt die Änderung.
Firmware und MQTT-Felder stehen im [PowerStream-README](../Software/ESP32_PowerStream/README.md).

Energiefluss V1.18 prüft die frischen ACT-Messwerte für den EcoFlow-Lade-Sollwert,
den PowerStream-Modus und die Ist-Leistung. Die historische EcoFlow-Diagnoseseite
verwendet für die Tastenbestätigung zusätzlich die unten erläuterte INFO-Meldung.

## Historischer MQTT-Testflow

Der Testtab hat einen MQTT-IN fuer respond, manuelle Injects fuer action und
einen Watchdog mit 90 s. Im urspruenglichen
[EcoFlow_MQTT_V1_4_Import.json](../Software/NodeRed/Archiv/EcoFlow_MQTT_V1_4_Import.json) hat der Parser drei Ausgaenge:

1. Steuerung des Watchdog-Triggers.
2. Messwertobjekt mit `bridge_status` und Messwertgueltigkeit.
3. Standard-WDOG-Status und reine INFO-/ERROR-Diagnose.

Nach Deploy startet INIT nur den Trigger. Es erzeugt weder kuenstliches Online
noch einen ESP-Befehl. INFO/HELP werden nicht als Lebenszeichen verwendet.
Retained ACT zeigt einen gespeicherten Cache, kann aber einen erkannten
Offline-/Timeout-Zustand nicht aufheben. Erst ein neues live ACT oder WDOG
bestaetigt ESP online. LWT und Timeout entwerten angezeigte Werte.

Der Flow veraendert keine bestehende `statusMap` und keine vorhandenen
Automationen. Fuer den Anschluss an den vorhandenen Systemstatus Ausgang 3
gezielt nach `payload.type === "WDOG"` filtern. INFO/ERROR koennen parallel im
Debug bleiben; Geraeteidentitaet und Originaltopic sind erhalten.

## Historische Dashboard-2-Erweiterung

[Archivierter Import](../Software/NodeRed/Archiv/EcoFlow_Dashboard2_V1_0_3_Import.json) enthält den vollständigen erweiterten
Testflow und aktualisiert die bisherigen Node-IDs. Den bisherigen Import damit
ersetzen/aktualisieren, nicht beide als unabhaengige Kopien betreiben. Dashboard
und manuelle Injects laufen durch dieselben Freigaben; Topics und Firmware-JSON
bleiben unveraendert. Siehe [Import und Bedienung](EcoFlow_Dashboard2_Test.md).

Der erweiterte **Dashboard-Controller V1.3** ersetzt den bisherigen Parser. Seine
vier Ausgaenge sind:

| Ausgang | Inhalt |
| --- | --- |
| 1 | UI-Snapshot, Freigaben und Messwerte; kein Geraetebefehl. |
| 2 | Gepruefter ausdruecklicher Befehl an `ecoflow/action`, QoS 0, Retain false. |
| 3 | System-WDOG und INFO-/ERROR-Diagnose, optionaler Link-out ohne Ziel. |
| 4 | Kick/Reset fuer den bestehenden 90-s-Watchdog. |

Ausgang 3 vor Anschluss an den bestehenden Systemstatus wie bisher auf
`payload.type === "WDOG"` filtern. Der UI-Import verbindet ihn nicht automatisch
mit einer vorhandenen globalen `statusMap` oder Steuerung.

Eine neue live ACT-/WDOG-Nachricht bestaetigt die Erreichbarkeit; Retain-Cache,
INFO/HELP, UI-Ticker und blosse Broker-Wiederverbindung tun dies nicht. Die UI
berechnet das Messwertalter aus Geraetealter plus Zeit seit MQTT-Empfang.
Brokerabbruch entwertet die Erreichbarkeit sofort. Bereits erhaltene historische
Bestaetigungen bleiben als Historie sichtbar, werden offline aber neutral gefaerbt.

Nur die passende live INFO mit `sensor: "ble_message"` und
`BESTAETIGT: DELTA meldet Lade-Sollwert … W` bestaetigt die lokale Anforderung.
Eine Sollwertanzeige im ACT oder eine ANGENOMMEN-/GESENDET-Meldung genuegt nicht.
Die 22-s-UI-Wartezeit enthaelt Reserve zum 15-s-Firmwarezeitlimit und erzeugt
keinen automatischen Wiederholungsbefehl. Deploy und Seitenaufruf senden weder
Lade- noch Diagnosebefehle.


### Ungueltige Eingangspakete ab UI V1.0.1

Der Dashboard-MQTT-IN ist auf **Buffer** statt automatisches JSON eingestellt.
Controller ab V1.2 prueft UTF-8 verlustfrei und parst anschliessend JSON. Bei einem
Fehler erscheint am Ausgang 3 eine lokale Diagnose `type: "ERROR"`,
`sensor: "mqtt_json"`, mit Fehlerart, Byteanzahl und Retain-Kennung. Sie wird
nicht an action oder respond zurueckpubliziert. Rohdaten werden nicht ausgegeben.
Das Paket erneuert weder Lebenszeichen noch Messwerte und bestaetigt keinen
Befehl; gueltige Folgepakete werden weiterverarbeitet.

### BLE-Phase und Debug ab Firmware V1.4.4 / UI V1.0.2

Der Sender kopiert die BLE-Phase nun aus dem lokalen Zustand in das JsonDocument,
bevor `fillState()` zurueckkehrt. Dies verhindert den nachgewiesenen ungueltigen
Speicherzugriff bei der spaeteren Serialisierung. Das JSON-Schema bleibt gleich.
START ist ein MQTT-Befehl an den ESP und erfordert in Controller V1.3 nur online
und kein aktives Update. Die Firmware prueft den tatsaechlichen BLE-Zustand.
Ladebefehle behalten ihre bisherigen strengeren Pruefungen.

Ausgang 1 traegt jetzt `ecoflowSource` (`mqtt`, `ui_tick`, `command`, `init`,
`broker` oder `timeout`). Nur `mqtt` erreicht den Werte-Debug. Ein UI-Tick sendet
weiterhin weder MQTT-Befehl noch Lebenszeichen; echte Publish-Intervalle bleiben
gleich. Die zusaetzliche Quelle wird nicht an die Firmware publiziert.
