# Energiefluss V1.18 für Node-RED

[Import herunterladen](Flow_Energiefluss_Zentrale_Steuerung_V1_18_Import.json) · [Firmware, BLE und Bibliotheken](../../README.md) · [Grafische Übersicht](../../docs/Uebersicht.md)

Die Dashboard-Seite **Energiefluss** steuert das Laden der EcoFlow DELTA 2 Max über die PowerDose und wechselt die Priorität des PowerStream. Das Dashboard zeigt Netzsaldo, PV-Erzeugung, Ist-/Sollwerte, Ladezustand und Verbindungsstatus.

Die älteren [Diagnose- und Testimporte](Archiv/README.md) sind separat abgelegt. Für den Anlagenbetrieb gilt der oben verlinkte V1.18-Import.

## Dashboard-Bilder

Die Aufnahmen zeigen die PV-Automatik von V1.17 mit Beispieldaten.

![Energiefluss V1.17 am Desktop mit Beispieldaten](../../docs/assets/Energiefluss_V1_17_Desktop_Beispieldaten.png)

<details>
<summary>Mobile Ansicht</summary>

![Energiefluss V1.17 am Smartphone mit Beispieldaten](../../docs/assets/Energiefluss_V1_17_Mobil_Beispieldaten.png)

</details>

## Einrichten

EcoFlow V1.4.10 und PowerStream V0.1.15 verwenden `MQTT_BROKER_HOST` aus der
jeweiligen lokalen `Zugangsdaten.h`. Vor dem Deploy die MQTT-Verbindung beider
Bridges prüfen und im Flow die dazu passenden Broker zuordnen.

1. **FlowFuse Dashboard 2** (`@flowfuse/node-red-dashboard`) und **BigTimer** (`node-red-contrib-bigtimer`) in der Node-RED-Palette bereitstellen.
2. Die bisherige PowerDose-PV-Schaltlogik deaktivieren, damit für `ssr2/action` nur ein Regler aktiv ist. Den Import **V1.18** einlesen. Bei einer früheren Energiefluss-Version übereinstimmende Nodes aktualisieren.
3. Im Import **TimiWho_Home**, Theme und MQTT-Zuordnung prüfen. Setze in beiden MQTT-Broker-Konfigurationen für EcoFlow und PowerStream den Host auf deinen eigenen Broker. `mqtt-broker.invalid` ist der Platzhalter, Port `1883` ist voreingestellt. PowerDose und Boiler verwenden in dieser Vorlage `localhost:1883`. Für astronomische Schaltzeiten im BigTimer die Beispielkoordinaten durch deinen Standort ersetzen. Den Link **Fronius · PowerFlow live** bei abweichenden Node-IDs mit dem Fronius-PowerFlow verbinden. Er liest `Body.Data.Site.P_Grid` und `P_PV`. Im Dashboard bezeichnet ein positiver Netzsaldo Einspeisung.
4. Falls der Boilerstatus genutzt wird, muss der Boiler auf `boiler2TimiWho/respond` senden und im Payload `device: "boiler2TimiWho"` melden. Der Energiefluss-Flow liest den Status für die Prioritätsverteilung. Die Boilersteuerung läuft eigenständig.
5. Deployen und **Energiefluss** öffnen. Standardpfad `/dashboard/energiefluss`, bei RedMatic `/addons/red/dashboard/energiefluss`. PowerDose- und PowerStream-Rückmeldung prüfen und anschließend den gewünschten Betriebsmodus wählen.

## Funktionen

| Bedienung | Verhalten |
| --- | --- |
| **AUTOMATIK** | BigTimer gibt das Ladezeitfenster vor. Im Fenster gilt **Speicher**, außerhalb **Versorgung**. EcoFlow startet mit 200 W. Danach regelt der Flow zwischen 150 W und dem einstellbaren Ladelimit von 200–1.200 W in 50-W-Schritten. |
| **POWERDOSE EIN** | Handbetrieb unabhängig von Zeitfenster und PV, auch während die Automatik auf PV wartet. Erst Speicher und 200 W bestätigen lassen, dann kann die Ladeleistung von 150 bis 1.200 W eingestellt werden. |
| **POWERDOSE AUS** | Automatik oder Handbetrieb beenden. Bei laufender Ladung nach Möglichkeit zuerst den Sollwert auf 200 W zurücksetzen. Zielzustand ist PowerDose **AUS** und PowerStream **Speicher**. |
| **Priorität** | EcoFlow oder Boiler zuerst. Bei Boiler-Vorrang reduziert eine berechnete Reserve das EcoFlow-Budget. Der Boilerflow steuert seine Heizstufen selbst. |
| **PV-Überschuss simulieren** | Ersetzt die Überschussgrundlage durch den eingegebenen Wert und schaltet echte Geräte. Für den Start muss PowerStream **Speicher** melden. Der Test kann Netzbezug verursachen und endet nach zehn Minuten oder über **TEST BEENDEN**. |

BigTimer unterstützt feste und astronomische Schaltzeiten. Der Flow speichert das Zeitprogramm unter `/usr/local/etc/config/pv-powerdose-zeitprogramm.jsonl`. Der Startwert für feste Zeiten liegt bei 08:00–18:00 Uhr.

## Regelung und Schutzmechanismen

- **50 W Reserve im laufenden Automatikbetrieb.** Bei 900 W verfügbarem Überschuss ergibt sich 850 W Sollwert, sofern Ladelimit und Boiler-Vorrang es erlauben. Bei 0–100 W Netzeinspeisung hält der Regler den Sollwert. Über 100 W erhöht er nach zwei aufeinanderfolgenden Fronius-Messungen. Bei Netzbezug senkt er bei der nächsten möglichen Änderung. Nach EcoFlow-Bestätigung wartet er auf einen neuen Fronius-Wert. Zwischen Reglerbefehlen liegen mindestens 5 Sekunden. Nahe der Abschaltgrenze können 150 W Mindestladeleistung die Reserve verkleinern.
- **Aufwecken nur bei Überschuss.** Fehlt PowerStream-Bluetooth zu Beginn eines freigegebenen Fensters, startet der einmalige automatische Aufwachversuch erst nach zwei aufeinanderfolgenden aktuellen Fronius-Werten ab 250 W gemessener Netzeinspeisung. Nach bestätigtem Speicherbetrieb werden verfügbare 200 W zum Weiterladen geprüft.
- **Gültige Rückmeldungen und geordnete Übergänge.** Befehle werden ohne MQTT-Retain gesendet. Der Regler verwirft zurückgehaltene Statusmeldungen beim Empfang und prüft Datenalter und Gerätezustand. Bevor PowerStream auf Versorgung wechselt, muss PowerDose AUS melden. Nach Reglerstart ist die Automatik aus, auch wenn der gespeicherte Zeitplan ein Ladefenster anzeigt. Der Regler fordert AUS und Speicher an. Bei fehlender Bluetooth-Verbindung bleibt der Speicherwechsel ausstehend.
- **Zeitbegrenztes Abschalten.** Unter 150 W verfügbarem Überschuss nach der nächsten relevanten Fronius-Messung, bei vollem Akku oder Ende des Zeitfensters soll EcoFlow vor AUS auf 200 W zurückgehen. Der Regler prüft die Sollwertbestätigung und fordert bei fehlender Bestätigung nach rund 32 Sekunden trotzdem AUS an. Die PowerDose erhält bei fehlender AUS-Rückmeldung eine Wiederholung nach ca. 16 Sekunden. Ein dauerhaft fehlender BigTimer-Status im laufenden Betrieb lässt das zuletzt gemeldete Zeitfenster wirksam.

Die Ablaufprüfung von V1.16 verwendete simulierte Messwerte und ein lokales Node-RED-Dashboard. V1.17 benennt das Dashboard-Profil und die Boiler-Kennung um. Seit V1.18 steht die Flow-Version in der Hilfe-Überschrift. Am 29.11.2026 wurde die Kombination aus EcoFlow V1.4.10, PowerStream V0.1.15 und Energiefluss V1.18 an TimiWhos Anlage erfolgreich getestet.
