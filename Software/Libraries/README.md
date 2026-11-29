# Versionierte Arduino-Bibliotheken

| Archiv | Verwendung | Herkunft |
| --- | --- | --- |
| [ArduinoJson 7.4.2](ArduinoJson-7.4.2.zip) | ZIP-Installation für beide Sketches | Arduino Library Manager, unverändertes Archiv |
| [NimBLE-Arduino 2.5.1](NimBLE-Arduino-2.5.1.zip) | ZIP-Installation für PowerStream HW51 | Arduino Library Manager, unverändertes Archiv |
| [ESP32 BLE Arduino aus Core 2.0.17](ESP32-BLE-Arduino-ESP32-2.0.17.zip) | Referenzkopie des Bluedroid-Stacks für DELTA 2 Max. Die Build-Version kommt über den Boardverwalter mit dem Core. | `libraries/BLE` aus Arduino-ESP32 2.0.17, mit Lizenz des Boardpakets. Die enthaltene `library.properties` nennt BLE-Version **2.0.0**. |

ArduinoJson und NimBLE-Arduino im jeweiligen Sketch über **Sketch → Bibliothek einbinden → ZIP-Bibliothek hinzufügen** bereitstellen. ESP32 BLE Arduino für den Build über das Boardpaket beziehen, damit die Core-Bibliothek eindeutig ausgewählt wird.

SHA-256 der Archive:

```text
5848dbc2a2eca7eb469710f64106195e90e6788a2365859f88c491214a108230  ArduinoJson-7.4.2.zip
8fb09b1cde59f4ca5e6172d620c379968db959a883209289a9315b03eec27fe2  NimBLE-Arduino-2.5.1.zip
4305fc3da8a45734d5fb1eda13e6c14d09821b42694530ce139ce08c5c28f90b  ESP32-BLE-Arduino-ESP32-2.0.17.zip
```
