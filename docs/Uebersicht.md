# Grafische Übersicht

[Startseite](../README.md) · [Energiefluss V1.18](../Software/NodeRed/README.md)

## Geräte und Datenfluss

```mermaid
flowchart TD
    F["Fronius · Netzsaldo und PV-Erzeugung"] --> N["Node-RED · Energiefluss V1.18"]
    T["BigTimer · Ladezeitfenster"] --> N
    B["Boiler · Status für Priorität"] --> N
    N <-->|MQTT| E["ESP32 EcoFlow"]
    N <-->|MQTT| P["ESP32 PowerStream"]
    N <-->|MQTT| D["PowerDose SSR2"]
    E <-->|BLE · Bluedroid| Delta["DELTA 2 Max"]
    P <-->|BLE · NimBLE| HW["PowerStream HW51"]
    D -->|AC-Ladeversorgung| Delta
```

Die Pfeile zeigen Messwerte, Steuerung und die AC-Ladeversorgung der DELTA. In Node-RED wird entschieden, wann die PowerDose schaltet und welcher PowerStream-Modus aktiv sein soll.

## Unterlagen und Dateien

```mermaid
flowchart TD
    Start["Haupt-README"] --> Betrieb["Betrieb und Einrichtung"]
    Start --> Technik["Firmware und Bibliotheken"]
    Betrieb --> NR["Node-RED"]
    Betrieb --> MQ["MQTT-Referenz"]
    Technik --> EF["ESP32 EcoFlow"]
    Technik --> PS["ESP32 PowerStream"]
    Technik --> ZIP["Bibliotheken als ZIP"]
    NR --> Aktuell["Import V1.18"]
    NR --> Archiv["Diagnose- und Testimporte"]
    Tests["Lokale Tests"] --> Archiv
```

| Bereich | Dateien im Repository |
| --- | --- |
| Betrieb | [Node-RED-Anleitung](../Software/NodeRed/README.md), [V1.18-Import](../Software/NodeRed/Flow_Energiefluss_Zentrale_Steuerung_V1_18_Import.json) und [MQTT-Referenz](MQTT.md) |
| Firmware und Build | [ESP32 EcoFlow](../Software/ESP32_EcoFlow/README.md), [ESP32 PowerStream](../Software/ESP32_PowerStream/README.md) und [Bibliotheken](../Software/Libraries/README.md) |
| Diagnose und Tests | [Importarchiv](../Software/NodeRed/Archiv/README.md), [Testanleitung](../tests/README.md) und [Bildmaterial](assets/README.md) |
