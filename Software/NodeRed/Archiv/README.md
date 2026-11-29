# Historische Node-RED-Importe

Für den Anlagenbetrieb den [aktuellen Import V1.18](../Flow_Energiefluss_Zentrale_Steuerung_V1_18_Import.json) verwenden. Die älteren Flows gehören zur Diagnose und zu den lokalen Tests. Historische und aktuelle Steuerflüsse getrennt betreiben.

| Archivdatei | Verwendung |
| --- | --- |
| [EcoFlow-Dashboard V1.0.3](EcoFlow_Dashboard2_V1_0_3_Import.json) | Historische EcoFlow-Diagnoseoberfläche und Vorlage für die Dashboard-Tests |
| [PowerStream-Dashboard V1.0.3](PowerStream_Dashboard2_V1_0_3_Import.json) | Historische PowerStream-Diagnoseoberfläche |
| [EcoFlow-MQTT V1.4](EcoFlow_MQTT_V1_4_Import.json) | Früherer MQTT-Parser mit manuellen Test-Injects |

Die drei JSON-Dateien basieren auf früheren Exporten. Trage bei Bedarf deinen MQTT-Broker anstelle von `mqtt-broker.invalid` ein. Die [Testanleitung](../../../tests/README.md) beschreibt ihre Verwendung.
