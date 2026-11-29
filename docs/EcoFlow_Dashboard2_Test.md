# EcoFlow Test – Dashboard 2

Historische Diagnoseseite · UI V1.0.2 · Firmwarekorrektur V1.4.4.
Die aktuelle Anlagensteuerung steht unter [Energiefluss V1.18](../Software/NodeRed/README.md).

Die manuelle Testseite erweitert den bestehenden EcoFlow-MQTT-Testflow. Sie
veraendert keine PV-Automation und setzt beim Deploy, Seitenaufruf oder
Browser-Neuladen keinen Lade-Sollwert.

## Import

1. Den vorhandenen Flow vor dem Austausch bei Bedarf als Node-RED-Export sichern.
2. **FlowFuse Dashboard 2** (`@flowfuse/node-red-dashboard`) verwenden. Geprueft
   wurde Version 1.34.1 mit Node-RED 4.1.3. Dashboard v1 reicht nicht aus.
3. [EcoFlow_Dashboard2_V1_0_3_Import.json](../Software/NodeRed/Archiv/EcoFlow_Dashboard2_V1_0_3_Import.json)
   ueber Node-RED → Import einlesen. Den vorhandenen EcoFlow-Testflow mit den
   identischen Node-IDs **aktualisieren/ersetzen**, nicht als neue Kopie anlegen.
   Der Import enthaelt sowohl den MQTT-Teil als auch die Dashboard-Erweiterung.
4. In der Konfiguration der neuen Seite **EcoFlow Test** das bestehende Dashboard
   **TimiWho_Home** und das vorhandene dunkle Theme waehlen/kontrollieren.
   Die Referenzen stammen aus dem vorhandenen TimiWho-Export:
   `ui-base 71efaf8d48c8e050`, `ui-theme 819deccab0855b90`.
   Bei abweichenden IDs die vorhandenen Eintraege zuordnen. Es ist bewusst
   keine zweite Dashboard-Basis und kein neues globales Theme enthalten.
5. Broker `mqtt-broker.invalid:1883`, ohne Anmeldung, und Topics `ecoflow/respond` /
   `ecoflow/action` kontrollieren. Die vorhandene Broker-Konfiguration wird
   wiederverwendet. Genau ein EcoFlow-MQTT-IN und ein 90-s-Trigger sollen aktiv sein.
6. Deployen. Im Menue des Dashboards **EcoFlow Test** oeffnen:
   RedMatic `/addons/red/dashboard/ecoflow-test`, sonst `/dashboard/ecoflow-test`.

Die vier Gruppen sind je sechs Spalten breit. Auf dem Handy stehen sie
untereinander, bei groesseren Bildschirmen in zwei Spalten. Der Seitenstil nutzt
die vorhandenen `timi-`-Farben und bleibt auf EcoFlow begrenzt. Die zentrale
Universal-CSS und andere Seiten werden nicht ersetzt.

## Anzeigen und Freigaben

| Anzeige | Bedeutung |
| --- | --- |
| ESP32 | ONLINE erst nach einem neuen live ACT/WDOG. LWT, Brokerabbruch oder 90-s-Timeout ergeben OFFLINE. Nach Deploy zunaechst unbekannt. |
| MQTT | Verbindung von Node-RED zum Broker. Allein keine Aussage ueber den ESP. |
| Bluetooth / DELTA | Aktuelle BLE-Verbindung oder Phase, einschliesslich manuell beendet. ENDE kann BLE offline schalten, waehrend der ESP online bleibt. |
| Messwerte | Nur bei online, BLE verbunden und gueltigem Alter bis 15 s aktuell. Auch die seit dem MQTT-Empfang vergangene Zeit wird mitgerechnet. |
| Letztes Lebenszeichen / Offline seit | Zeitpunkte der laufenden Node-RED-Sitzung; kein persistentes Langzeitarchiv. Bei erneuter Erreichbarkeit heisst das Feld Zuletzt offline. |
| Messwertkarten | Akku, gemeldeter Lade-Sollwert, Gesamt- und AC-Leistungen, Chiptemperatur, WLAN-Signal. 0 W / 0 % sind echte Werte. Fehlende oder alte Werte erscheinen als Strich. |

Retained Startdaten heben einen Offline-Zustand nicht auf. INFO/HELP und der
UI-Sekundentakt setzen den Watchdog nicht zurueck. Die UI zeigt auch CPU-Takt,
freien Heap, Pakete/Fehler und die zuletzt ausdruecklich abgefragte IP.

## Bedienung

- **200–1200 W:** elf Buttons in 100-W-Schritten. Gruen markiert den frisch
  gemeldeten Geraete-Sollwert, nicht bloss den angeklickten Wunschwert.
- **ZURUECK:** stellt den am Anfang der aktuellen BLE-Sitzung gelesenen Sollwert
  wieder her. Dieser Originalwert kann ausserhalb der elf Testschritte liegen.
- **BLE BEENDEN / BLE STARTEN:** vorhandene ENDE-/START-Befehle. WLAN, MQTT und OTA
  bleiben bei ENDE erreichbar. START ist bei online erreichbarem ESP und ohne
  Update verfuegbar, auch ohne BLE-Messwerte/Phasentext. Bei bereits laufendem
  BLE-Test lehnt die Firmware einen doppelten Start mit entsprechender Info ab.
- **STATUS / VERSION / IP ABFRAGEN / HELP:** ausdrueckliche Diagnosebefehle.
  Erst IP ABFRAGEN erzeugt nach einer gueltigen IPv4-Antwort den Link zum
  bestehenden `/update`-Upload. Zugangsdaten stehen nicht im Flow.
- **NEUSTART (2×):** erster Klick aktiviert die Bestaetigung; innerhalb von acht
  Sekunden ein zweites Mal klicken. Erst dann wird RESET gesendet.
- **Hilfe / Testablauf** und **Letzte Rueckmeldungen** sind standardmaessig eingeklappt.

Gesperrte Buttons sind abgedunkelt. Die serverseitige Pruefung bleibt auch fuer
die bisherigen manuellen Injects aktiv: keine Ladesteuerung bei offline,
veralteten Daten, fehlender BLE-Anmeldung/Originalwert, offener Anforderung,
aktivem Update oder Firmware unter V1.4.3. Der konkrete Grund erscheint im
Ladebereich. Diagnosebefehle benoetigen einen erreichbaren ESP.

**ANGENOMMEN oder GESENDET ist keine Bestaetigung.** Die Anzeige wartet auf eine
passende live INFO `BESTAETIGT: DELTA meldet Lade-Sollwert … W`. Nur diese kann
den lokal angeforderten Wert bestaetigen. Ein ACT mit gleichem Wert reicht
hierfuer nicht. Bei Fehler/Abbruch oder nach 22 Sekunden ohne Rueckmeldung bleibt
das Ergebnis unbestaetigt; kein automatischer Neuversuch. Die Firmware hat ihr
eigenes 15-s-Zeitlimit. Eine weiter gemeldete offene Firmware-Anforderung sperrt
neue Ladebefehle auch nach Ablauf der lokalen Wartezeit.

## Manueller Test am Geraet

1. EcoFlow-App schliessen, ESP einschalten und ONLINE, Bluetooth verbunden sowie
   aktuelle Messwerte abwarten. Werte mit DELTA-Anzeige / App vergleichen.
2. Einen erlaubten Wert, zum Beispiel **800 W**, anklicken. Es soll genau ein
   Befehl entstehen, die Tasten sollen kurz sperren und anschliessend die echte
   Bestaetigung samt Uhrzeit erscheinen. Sollwert und reale Aufnahme getrennt
   beurteilen: ein Sollwert von 800 W erzwingt bei fehlendem AC-Eingang keine Aufnahme.
3. Weitere gewuenschte Schritte pruefen, anschliessend **ZURUECK** testen.
4. **BLE BEENDEN**: Bluetooth manuell beendet, ESP weiter online, Ladebuttons
   gesperrt; **BLE STARTEN** bleibt bei online erreichbarem ESP verfuegbar.
   Nach START werden die Ladebuttons erst nach Anmeldung/aktuellen AC-Daten
   wieder freigegeben.
5. **IP ABFRAGEN** und Upload-Link kontrollieren. Der Link oeffnet die vorhandene
   authentifizierte ESP-Webseite; er fuehrt keinen Upload aus.
6. ESP-Stromversorgung unterbrechen: LWT bzw. spaetestens 90-s-Timeout abwarten.
   OFFLINE und gesperrte Tasten kontrollieren. Wieder einschalten: erst live
   Meldungen duerfen ONLINE setzen. BLE-Ausfall und Brokerabbruch getrennt testen.
7. Browser neu laden: kein automatischer Befehl. **NEUSTART (2×)** optional
   gezielt testen, danach erneute Erreichbarkeit pruefen.

Ein ESP-Neustart oder ENDE setzt den in der DELTA gespeicherten Sollwert nicht
automatisch zurueck. Diese Seite ist eine manuelle Bedienung; keine dauerhafte
PV-Ueberschussregelung.

## Nachgewiesene lokale Pruefungen

### Korrektur V1.0.2 / Firmware V1.4.4: grauer START-Button

Die weitere Diagnose zeigte einen Fehler im ESP-Snapshot: das lokale konstante
Phasen-Array wurde in ArduinoJson 7.4.2 nur per Adresse gespeichert. Vor der
Serialisierung war dessen Speicher nicht mehr gueltig. V1.4.4 kopiert den Text
mit `String(s.phase)` ins JsonDocument. Fuer die Ursachenbehebung ist ein neuer
Firmware-Upload erforderlich; die bisherigen privaten Zugangsdaten bleiben gleich.

Zusaetzlich ist die START-Freigabe im Controller V1.3 nur noch von ESP online und
keinem aktiven Update abhaengig. Fehlender/alter BLE-Text, alte AC-Messungen oder
ein alter Messwertcache sperren den Wiederanlauf nicht. Offline bzw. nur ein
Retain-Cache ohne live Lebenszeichen gibt START weiterhin nicht frei. Die
Firmware prueft Stage::Finished selbst und startet keinen laufenden Test doppelt.
Die Ladebuttons behalten ihre Daten-/Verbindungs-/Befehlspruefungen.

Ein Switch vor dem Werte-Debug laesst nur `ecoflowSource: mqtt` durch. Der
sekündliche UI-Takt (`ui_tick`) aktualisiert weiterhin die Seite, erscheint aber
nicht mehr wie eine empfangene MQTT-Nachricht im Debug. Die originalen ESP-
Sendeintervalle bleiben ACT 5 s und WDOG 60 s; Diagnosen sind ereignisbezogen.

Die START-Korrektur wurde auch in der echten FlowFuse-Dashboard-1.34.1-Seite
mit einem lokalen MQTT-Geraet bedient: nur WDOG ohne BLE-Snapshot → START aktiv,
Ladetasten gesperrt; ENDE mit fehlendem Phasentext und 252/254 s alten Messungen
→ START aktiv; nach START und frischen Daten → Ladebuttons aktiv. Browser-
Neuladen sendet keinen Befehl; 390-px-Mobilansicht ohne Ueberlauf/JS-Fehler.

Der ESP32-S3-Vorlagenbuild V1.4.4 mit Core 2.0.17 / ArduinoJson 7.4.2 ist
vollstaendig erfolgreich (1.312.377 Byte App, 68.248 Byte globale Variablen).
Privat konfigurierte Firmware selbst bauen und danach vor Ort pruefen.

### Korrektur V1.0.1: sporadisch Invalid JSON string

Der MQTT-IN empfaengt jetzt einen rohen Buffer. Bisher stand er auf automatische
JSON-Konvertierung: Node-RED verwirft ungueltiges UTF-8 dabei bereits vor dem
Dashboard-Controller mit `Invalid JSON string`; syntaktisch ungueltiges JSON
hat eine eigene Parserfehlermeldung. Der Controller ab V1.2 prueft UTF-8 und
JSON selbst. Eine ungueltige Nachricht wird verworfen und am vorhandenen
System-/Fehler-Ausgang als `ERROR`, Sensor `mqtt_json`, mit Fehlerart und
Byteanzahl gemeldet. Der Rohinhalt wird nicht im Diagnosepaket ausgegeben.

Das fehlerhafte Paket setzt weder ONLINE noch den Watchdog zurueck, ersetzt
keine Messwerte und bestaetigt keinen Ladebefehl. Weitere gueltige Nachrichten
werden normal verarbeitet. Diese erste Empfangskorrektur beseitigte noch nicht die Ursache beim Sender.
Die spaetere Korrektur V1.4.4 oben behebt den nachgewiesenen Speicherfehler.
Den bestehenden UI-Import erneut aktualisieren/ersetzen und deployen sowie
fuer die Ursachenbehebung auch die korrigierte Firmware hochladen.

Mit `node tests/check_dashboard.cjs` laeuft ohne weitere npm-Abhaengigkeit ein
Test der tatsaechlich eingebetteten Function-Skripte und Flow-Struktur:
Retain/Offline, 90-s-Trigger-Verkabelung, Datenalter, 0-Werte, Freigaben, echte
Bestaetigung, Fehler, Zeitlimits, Reconnect, Reset-Doppelklick und elf Ladebuttons.
Zusaetzlich gueltige UTF-8-Buffer und JSON-Strings, ungueltige UTF-8-Bytes,
abgeschnittenes JSON, Klartext/Leerpakete, Retain bei fehlerhaften Daten und
fehlende Bestaetigung durch ein beschaedigtes Paket.

`tests/check_dashboard_mqtt.cjs` prueft den echten Node-RED-MQTT-Eingang mit
lokalem Aedes-Broker. Optionale Testabhaengigkeiten und Aufruf stehen im Skript.
Er reproduziert die alte Meldung mit ungueltigem UTF-8 und prueft anschliessend
den neuen Empfang inklusive weiterer gueltiger Daten. Keine Verbindung zum
Haus-Broker und keine Geraetebefehle.

Zusaetzlich wurde die echte Seite mit Node-RED 4.1.3, FlowFuse Dashboard 1.34.1,
lokalem MQTT-Simulator und Chrome Headless 142 bedient:

- Desktop 1440 px und Handy 390 px ohne horizontales Ueberlaufen, Hilfe eingeklappt.
- Kein Befehl bei Aufruf, Refresh oder Groessenaenderung.
- 800-W-Anforderung genau einmal, wartende Sperre, passende Bestaetigung und
  korrekte gruene Markierung des gemeldeten Sollwerts.
- BLE ENDE/START, IP-Link, Neustart mit zweitem Klick und Wiederverbindung.
- Abrupter MQTT-Geraeteabbruch: OFFLINE, Ladebuttons deaktiviert und abgedunkelt.
- Keine JavaScript-Browserfehler.

Die historischen UI-Prüfungen nutzten simulierte Werte. Der Anlagentest der
aktuellen Energiefluss-Steuerung steht im [Projektnachweis](../README.md#projektunterlagen-und-nachweis).
Die ersten UI-Prüfungen verwendeten V1.4.3. Die darauf folgende Korrektur
V1.4.4 gehörte zu diesem historischen Teststand. Die aktuell unterstützten
Firmware-Stände stehen in der [Haupt-README](../README.md#aktueller-stand).

Die Desktop- und Mobilansicht der aktuellen Anlagensteuerung stehen unter
[Dashboard-Bilder in der Energiefluss-Anleitung](../Software/NodeRed/README.md#dashboard-bilder).
