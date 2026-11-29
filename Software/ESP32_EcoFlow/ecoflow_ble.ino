/******************************************************************************
 * Lokale DELTA-2-Max-Sitzung mit Bluedroid aus Arduino-ESP32 2.0.17.
 * Protokollgrundlage: rabits/ha-ef-ble, Delta2Max / encrypt_type 7 / Paket V2.
 * Kryptografie und Rahmen-Codec: lightheaded/bledash-esp32, siehe Lizenzen.
 ******************************************************************************/

/**
   @autor    TimiWho
   @version  1.2
   @created  25.11.2026
   @updated  27.11.2026 | LADE150 bis LADE1200 in 50-W-Schritten
*/

namespace bluetooth {

enum class Stage { Finished, PublicKey, KeyInfo, AuthStatus, Authentication, Ready };

// Deklarationen fuer den Arduino-INO-Preprozessor. Logik und Paketformat bleiben erhalten.
void finishTest(const char* message);
void enterStage(Stage next);
bool writeFrame(const std::vector<uint8_t>& frame);
bool sendCommand(const uint8_t* payload, size_t length);
bool sendDevicePacket(const ecoflow::Packet& packet);
bool sendPacket(uint8_t commandId, const uint8_t* payload, size_t length);
void printChipTemperature();
void printHelp();
void setChargingWatts(unsigned watts);
void handleSerialCommand(String command);
void readSerialCommands();
void onNotification(BLERemoteCharacteristic*, uint8_t* data, size_t length, bool);
std::vector<uint8_t> decryptIncoming(const uint8_t* data, size_t length);
void authenticate();
void handleCommand(const std::vector<uint8_t>& payload);
void printTelemetry(const ecoflow::Packet& packet);
void handlePacket(const ecoflow::Packet& packet);
void handleFrame(const ecoflow::EncFrame& frame);
void processReceiveBuffer();
void refreshState();


BLEClient* client = nullptr;
BLERemoteCharacteristic* writeChannel = nullptr;
StreamBufferHandle_t receiveStream = nullptr;
std::atomic<bool> receiveOverflow(false);
std::vector<uint8_t> receiveBuffer;
Stage stage = Stage::Finished;
uint32_t stageStarted = 0;
uint32_t lastMessage = 0;
uint32_t telemetryCount = 0;
uint32_t packetErrors = 0;
int reportedChargeWatts = -1;
int originalChargeWatts = -1;
int pendingChargeWatts = -1;
uint32_t chargeCommandStarted = 0;
char serialLine[32];
size_t serialLineLength = 0;
bool serialLineOverflow = false;
bool startRequested = false;
bool userStopped = false;
bool connecting = false;
uint32_t retryStarted = 0;
BridgeState values;
void refreshState();
uint8_t privateKey[21];
uint8_t publicKey[40];
uint8_t sessionKey[16];
uint8_t sessionIv[16];
std::unique_ptr<BLEAdvertisedDevice> detectedTarget;
int detectedEncryptionType = -1;
bool targetSerialConflict = false;
unsigned scanEvents = 0;
std::set<std::string> reportedAdvertisements;

// ============================================================================
// SCAN MIT WIEDERHOLTEN WERBEPAKETEN UND ADRESSVERGLEICH
// ============================================================================
class TargetScanCallbacks : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice candidate) override {
    scanEvents++;
    const std::string address = candidate.getAddress().toString();
    const std::string manufacturer = candidate.getManufacturerData();
    const std::string name = candidate.getName();
    const bool knownAddress = address == ECOFLOW_BLE_ADDRESS;
    const bool ecoflowManufacturer = manufacturer.size() >= 2
        && static_cast<uint8_t>(manufacturer[0]) == 0xB5
        && static_cast<uint8_t>(manufacturer[1]) == 0xB5;
    const bool hasSerial = ecoflowManufacturer && manufacturer.size() >= 19;
    const bool matchingSerial = hasSerial && manufacturer.compare(3, 16, ECOFLOW_SERIAL) == 0;

    // Name und Herstellerdaten koennen in unterschiedlichen Werbepaketen kommen.
    // Je Adresse/Herstellerdatenlaenge einmal protokollieren, damit beides sichtbar ist.
    const std::string reportKey = address + "/" + std::to_string(manufacturer.size());
    if (reportedAdvertisements.size() < 40 && reportedAdvertisements.insert(reportKey).second) {
      bridgePrintf("SCAN: Adresse=%s | Name=%s | RSSI=%d | Herstellerdaten=%u Bytes\n",
                    address.c_str(), name.empty() ? "(leer)" : name.c_str(),
                    candidate.getRSSI(), static_cast<unsigned>(manufacturer.size()));
    }
    if (knownAddress && hasSerial && !matchingSerial) {
      targetSerialConflict = true;
      return;
    }
    if (!knownAddress && !matchingSerial) {
      return;
    }
    // Vollstaendige Herstellerdaten haben Vorrang vor einem reinen Namenspaket.
    if (!detectedTarget || matchingSerial) {
      detectedTarget.reset(new BLEAdvertisedDevice(candidate));
    }
    if (matchingSerial && manufacturer.size() >= 25) {
      detectedEncryptionType = (static_cast<uint8_t>(manufacturer[24]) >> 3) & 7;
    }
  }
};
TargetScanCallbacks targetScanCallbacks;

// ============================================================================
// TESTENDE UND BEGRENZTE BLE-UEBERTRAGUNG
// ============================================================================
void finishTest(const char* message) {
  stage = Stage::Finished;
  connecting = false;
  startRequested = false;
  retryStarted = millis();
  bridgePrintln(message);
  if (client != nullptr && client->isConnected()) {
    client->disconnect();
    const uint32_t disconnectStarted = millis();
    while (client->isConnected() && millis() - disconnectStarted < 500) {
      delay(10);
    }
  }
  if (pendingChargeWatts >= 0) {
    bridgePrintf("Offener Ladebefehl %d W wurde noch nicht durch Geraetedaten bestaetigt.\n",
                  pendingChargeWatts);
    pendingChargeWatts = -1;
  }
  if (reportedChargeWatts >= 0) {
    bridgePrintf("Zuletzt vom Geraet gemeldeter Lade-Sollwert: %d W\n", reportedChargeWatts);
  }
  // Nach Testende auch den Controller abschalten und den CPU-Takt reduzieren.
  if (client != nullptr) BLEDevice::deinit(false);
  // Nach Abschalten des Stacks sind auch verspaetete BLE-Callbacks beendet.
  // Eventuelle Peer-Eintraege bereinigen, bevor das Clientobjekt freigegeben wird.
  for (const auto& peer : BLEDevice::getPeerDevices(true)) {
    if (peer.second.peer_device == client) {
      BLEDevice::removePeerDevice(peer.first, true);
    }
  }
  delete client;
  client = nullptr;
  writeChannel = nullptr;
  setCpuFrequencyMhz(80);
  memset(privateKey, 0, sizeof(privateKey));
  memset(sessionKey, 0, sizeof(sessionKey));
  lastMessage = millis();
  bridgePrintln("TEST BEENDET. Bluetooth abgeschaltet. START startet einen neuen Test ohne USB-Neuverbindung.");
  refreshState();
}

void enterStage(Stage next) {
  stage = next;
  connecting = false;
  stageStarted = millis();
  refreshState();
}

bool writeFrame(const std::vector<uint8_t>& frame) {
  if (client == nullptr || !client->isConnected() || writeChannel == nullptr) {
    return false;
  }
  const size_t chunkSize = std::min<size_t>(client->getMTU() - 3, 180);
  for (size_t offset = 0; offset < frame.size(); offset += chunkSize) {
    const size_t length = std::min(chunkSize, frame.size() - offset);
    writeChannel->writeValue(const_cast<uint8_t*>(frame.data() + offset), length, true);
    if (!client->isConnected()) {
      return false;
    }
    delay(10);
  }
  return true;
}

bool sendCommand(const uint8_t* payload, size_t length) {
  return writeFrame(ecoflow::encodeEncPacket(ecoflow::FrameType::kCommand, payload, length));
}

bool sendDevicePacket(const ecoflow::Packet& packet) {
  const auto inner = ecoflow::encodePacketV2(packet);
  const auto encrypted = ecoflow::aes128CbcEncryptPkcs7(
      sessionKey, sessionIv, inner.data(), inner.size());
  return writeFrame(ecoflow::encodeEncPacket(
      ecoflow::FrameType::kData, encrypted.data(), encrypted.size()));
}

bool sendPacket(uint8_t commandId, const uint8_t* payload, size_t length) {
  ecoflow::Packet packet;
  packet.src = 0x21;
  packet.dst = 0x35;
  packet.cmdSet = 0x35;
  packet.cmdId = commandId;
  if (length > 0) {
    packet.payload.assign(payload, payload + length);
  }
  return sendDevicePacket(packet);
}

// ============================================================================
// CHIPTEMPERATUR UND MANUELLE LADEBEFEHLE
// ============================================================================
void printChipTemperature() {
  const float chipTemperature = temperatureRead();
  values.temperature = chipTemperature;
  values.cpuMHz = getCpuFrequencyMhz();
  if (std::isfinite(chipTemperature)) {
    bridgePrintf("ESP32: Chiptemperatur=%.1f C | CPU=%u MHz\n",
                  chipTemperature, getCpuFrequencyMhz());
  } else {
    bridgePrintln("ESP32: Chiptemperatur momentan nicht verfuegbar.");
  }
}

void printHelp() {
  bridgePrintln("BEFEHLE: START | LADE<Watt> | ZURUECK | STATUS | ENDE | HILFE");
  bridgePrintln("LADE150 bis LADE1200 in 50-W-Schritten. Test: LADE200, LADE250, LADE150.");
  bridgePrintln("Jeden Befehl mit Neue Zeile oder CR+LF absenden.");
  bridgePrintln("ZURUECK stellt den beim Teststart gemeldeten Lade-Sollwert wieder her.");
}

void setChargingWatts(unsigned watts) {
  if (stage != Stage::Ready) {
    bridgePrintln("Bitte zuerst die erfolgreiche Anmeldung abwarten.");
    return;
  }
  if (originalChargeWatts < 0) {
    bridgePrintln("Bitte den zuerst gemeldeten Geraete-Sollwert abwarten, damit ZURUECK verfuegbar ist.");
    return;
  }
  if (pendingChargeWatts >= 0) {
    bridgePrintln("Bitte die Bestaetigung oder das Zeitlimit des laufenden Ladebefehls abwarten.");
    return;
  }
  if (!isDeviceChargingSetpoint(watts)) {
    bridgePrintln("Lade-Sollwert ausserhalb des unterstuetzten Bereichs.");
    return;
  }
  // DELTA 2 Max, Referenz set_ac_charging_speed:
  // src=0x20, dst=0x04, cmdSet=0x20, cmdId=0x45.
  // FF FF lassen das Schnellladefeld unberuehrt. Letztes FF behaelt die Ladepause.
  ecoflow::Packet packet;
  packet.src = 0x20;
  packet.dst = 0x04;
  packet.cmdSet = 0x20;
  packet.cmdId = 0x45;
  packet.payload = {0xFF, 0xFF, static_cast<uint8_t>(watts & 0xFF),
                    static_cast<uint8_t>(watts >> 8), 0xFF};
  pendingChargeWatts = watts;
  chargeCommandStarted = millis();
  if (!sendDevicePacket(packet)) {
    pendingChargeWatts = -1;
    bridgePrintln("Ladebefehl konnte nicht vollstaendig uebertragen werden. Geraete-Sollwert pruefen.");
    return;
  }
  bridgePrintf("LADEBEFEHL GESENDET: %u W. Warte auf gemeldeten Geraete-Sollwert ...\n", watts);
}

void handleSerialCommand(String command) {
  command.trim();
  command.toUpperCase();
  if (bridgePauseRequested()) { bridgePrintln("Update / Neustart aktiv. Befehl nicht ausgefuehrt."); return; }
  if (command.length() == 0) {
    return;
  }
  if (command == "START") {
    if (stage == Stage::Finished) {
      userStopped = false;
      startRequested = true;
    } else {
      bridgePrintln("Test laeuft bereits. Zum Wiederholen erst ENDE, dann START senden.");
    }
  } else if (command.startsWith("LADE")) {
    unsigned watts = 0;
    if (parseChargingCommand(command.c_str(), watts)) setChargingWatts(watts);
    else bridgePrintln("Ladebefehl ungueltig. LADE150 bis LADE1200 in 50-W-Schritten.");
  } else if (command == "ZURUECK") {
    if (originalChargeWatts >= 0) {
      setChargingWatts(originalChargeWatts);
    } else {
      bridgePrintln("Urspruenglicher Lade-Sollwert noch unbekannt. STATUS pruefen.");
    }
  } else if (command == "VERSION") {
    bridgePrintf("VERSION: %s\n", v_gen);
  } else if (command == "STATUS") {
    bridgePrintf("STATUS: Phase=%u | Geraete-Sollwert=%d W | Urspruenglich=%d W | Offen=%d W\n",
                  static_cast<unsigned>(stage), reportedChargeWatts,
                  originalChargeWatts, pendingChargeWatts);
    printChipTemperature();
  } else if (command == "ENDE") {
    if (pendingChargeWatts >= 0) {
      bridgePrintln("Bitte die Bestaetigung oder das Zeitlimit des laufenden Ladebefehls abwarten.");
    } else {
      userStopped = true;
      finishTest("Test auf Benutzerbefehl beendet. Der eingestellte Lade-Sollwert bleibt in der DELTA erhalten.");
    }
  } else if (command == "HILFE" || command == "HELP") {
    printHelp();
  } else {
    bridgePrintln("Unbekannter Befehl. HILFE zeigt die verfuegbaren Befehle.");
  }
}

void readSerialCommands() {
  while (Serial.available() > 0) {
    const char value = Serial.read();
    if (value == '\r' || value == '\n') {
      if (serialLineOverflow) {
        bridgePrintln("Befehl zu lang. Bitte erneut eingeben.");
      } else {
        serialLine[serialLineLength] = '\0';
        handleSerialCommand(String(serialLine));
      }
      serialLineLength = 0;
      serialLineOverflow = false;
    } else if (serialLineLength < sizeof(serialLine) - 1) {
      serialLine[serialLineLength++] = value;
    } else {
      serialLineOverflow = true;
    }
  }
}

// Der BLE-Callback puffert nur Bytes. Auswertung und BLE-Schreibzugriffe laufen
// im Bluetooth-Arbeitstask. Dadurch blockiert die Anmeldung den BLE-Callback nicht.
// Netzwerk-Loop und BLE-Task tauschen nur Puffer und Snapshots aus.
void onNotification(BLERemoteCharacteristic*, uint8_t* data, size_t length, bool) {
  if (xStreamBufferSend(receiveStream, data, length, 0) != length) {
    receiveOverflow.store(true);
  }
}

// EcoFlow sendet je nach Firmware mit PKCS#7 oder mit ungekuerzten AES-Bloecken.
// Der innere Paketrahmen prueft anschliessend Laenge und CRC der Nutzdaten.
std::vector<uint8_t> decryptIncoming(const uint8_t* data, size_t length) {
  const size_t aligned = length - length % 16;
  if (aligned == 0) {
    return {};
  }
  std::vector<uint8_t> plain(aligned);
  ecoflow::aes128CbcDecrypt(sessionKey, sessionIv, data, aligned, plain.data());
  const uint8_t padding = plain.back();
  if (padding >= 1 && padding <= 16
      && std::all_of(plain.end() - padding, plain.end(),
                     [padding](uint8_t value) { return value == padding; })) {
    plain.resize(aligned - padding);
  }
  return plain;
}

// ============================================================================
// ANMELDUNG MIT DER BEREITS AN DAS GERAET GEBUNDENEN BENUTZER-ID
// ============================================================================
void authenticate() {
  uint8_t payload[32];
  ecoflow::buildAuthPayload(ECOFLOW_USER_ID, ECOFLOW_SERIAL, payload);
  enterStage(Stage::Authentication);
  bridgePrintln("ANMELDUNG: Kontozuordnung wird geprueft ...");
  if (!sendPacket(0x86, payload, sizeof(payload))) {
    finishTest("Anmeldepaket konnte nicht uebertragen werden.");
  }
  memset(payload, 0, sizeof(payload));
}

void handleCommand(const std::vector<uint8_t>& payload) {
  if (stage == Stage::PublicKey && payload.size() >= 43 && payload[0] == 0x01) {
    if (payload[1] != 0 || (payload[2] >= 1 && payload[2] <= 4)) {
      finishTest("Abweichende Antwort beim Schluesselaustausch.");
      return;
    }
    if (!uECC_valid_public_key(payload.data() + 3, uECC_secp160r1())) {
      finishTest("Ungueltiger oeffentlicher Geraeteschluessel.");
      return;
    }
    uint8_t sharedSecret[20];
    if (!ecoflow::ecdhSharedSecret(privateKey, payload.data() + 3, sharedSecret)) {
      finishTest("Schluesselaustausch fehlgeschlagen.");
      return;
    }
    ecoflow::deriveIvFromShared(sharedSecret, sessionIv);
    memcpy(sessionKey, sharedSecret, 16);
    memset(sharedSecret, 0, sizeof(sharedSecret));
    memset(privateKey, 0, sizeof(privateKey));
    enterStage(Stage::KeyInfo);
    bridgePrintln("SCHLUESSELAUSTAUSCH OK. Sitzungsschluessel anfordern ...");
    const uint8_t request = 0x02;
    if (!sendCommand(&request, 1)) {
      finishTest("Sitzungsschluessel konnte nicht angefordert werden.");
    }
    return;
  }

  if (stage == Stage::KeyInfo && payload.size() >= 33 && payload[0] == 0x02) {
    std::vector<uint8_t> decrypted = decryptIncoming(payload.data() + 1, payload.size() - 1);
    if (decrypted.size() < 18) {
      finishTest("Antwort zum Sitzungsschluessel konnte nicht entschluesselt werden.");
      return;
    }
    const size_t position = static_cast<size_t>(decrypted[16]) * 16
        + static_cast<size_t>((decrypted[17] - 1) & 0xFF) * 256;
    if (position + 16 > kEcoflowKeyTableLen) {
      finishTest("Geraet verlangt einen nicht unterstuetzten Schluesselindex.");
      return;
    }
    ecoflow::genSessionKey(decrypted.data() + 16, decrypted.data(), sessionKey);
    std::fill(decrypted.begin(), decrypted.end(), 0);
    enterStage(Stage::AuthStatus);
    bridgePrintln("SITZUNGSSCHLUESSEL OK. Anmeldestatus anfordern ...");
    if (!sendPacket(0x89, nullptr, 0)) {
      finishTest("Anmeldestatus konnte nicht angefordert werden.");
    }
  }
}

// ============================================================================
// DELTA-2-MAX-MESSWERTE AUS DEN DOKUMENTIERTEN HEARTBEAT-STRUKTUREN
// ============================================================================
void printTelemetry(const ecoflow::Packet& packet) {
  const auto& payload = packet.payload;
  uint16_t inputWatts;
  uint16_t outputWatts;
  if (packet.src == 0x02 && packet.cmdSet == 0x20 && packet.cmdId == 0x02
      && payload.size() >= 19 && payload[14] <= 100
      && ecoflow::readU16LE(payload, 17, inputWatts)
      && ecoflow::readU16LE(payload, 15, outputWatts)) {
    telemetryCount++;
    values.soc = payload[14]; values.input = inputWatts; values.output = outputWatts;
    values.pdAt = millis();
    bridgePrintf("MESSWERT: Akku=%u %% | Eingang gesamt=%u W | Ausgang gesamt=%u W\n",
                  payload[14], inputWatts, outputWatts);
  }
  if (packet.src == 0x04 && packet.cmdId == 0x02
      && ecoflow::readU16LE(payload, 9, inputWatts)
      && ecoflow::readU16LE(payload, 11, outputWatts)) {
    telemetryCount++;
    values.acInput = inputWatts; values.acOutput = outputWatts; values.acAt = millis();
    bridgePrintf("MESSWERT: AC-Eingang=%u W | AC-Ausgang=%u W\n", inputWatts, outputWatts);
    uint16_t chargeWatts;
    if (ecoflow::readU16LE(payload, 57, chargeWatts) && isDeviceChargingSetpoint(chargeWatts)) {
      reportedChargeWatts = chargeWatts;
      values.chargeAt = values.acAt;
      if (originalChargeWatts < 0) {
        originalChargeWatts = chargeWatts;
        bridgePrintf("URSPRUENGLICHER LADE-SOLLWERT: %u W\n", chargeWatts);
      }
      bridgePrintf("GERAETE-SOLLWERT: %u W | Wechselrichtermeldung=%u Bytes\n",
                    chargeWatts, static_cast<unsigned>(payload.size()));
      if (pendingChargeWatts == reportedChargeWatts) {
        bridgePrintf("BESTAETIGT: DELTA meldet Lade-Sollwert %d W\n", reportedChargeWatts);
        pendingChargeWatts = -1;
      }
    } else {
      bridgePrintf("Wechselrichtermeldung=%u Bytes; Lade-Sollwert noch nicht auswertbar.\n",
                    static_cast<unsigned>(payload.size()));
    }
  }
}

void handlePacket(const ecoflow::Packet& packet) {
  const bool authReply = packet.src == 0x35 && packet.cmdSet == 0x35;
  if (stage == Stage::AuthStatus && authReply) {
    authenticate();
    return;
  }
  if (stage == Stage::Authentication && authReply && packet.cmdId == 0x86) {
    if (packet.payload.size() != 1 || packet.payload[0] != 0) {
      bridgePrintf("ANMELDUNG ABGELEHNT. Antwortcode: 0x%02X\n",
                    packet.payload.empty() ? 0xFF : packet.payload[0]);
      finishTest("Kontozuordnung der DELTA und Benutzer-ID pruefen.");
      return;
    }
    enterStage(Stage::Ready);
    lastMessage = millis();
    bridgePrintln("ANMELDUNG OK. Manueller Ladetest bereit. ENDE trennt die Verbindung.");
    printHelp();
    printChipTemperature();
    return;
  }
  if (stage == Stage::Ready) {
    if (packet.src == 0x04 && packet.cmdSet == 0x20 && packet.cmdId == 0x45) {
      bridgePrintf("RUECKMELDUNG LADEBEFEHL: %u Bytes", static_cast<unsigned>(packet.payload.size()));
      for (uint8_t value : packet.payload) {
        bridgePrintf(" %02X", value);
      }
      bridgePrintln();
    }
    printTelemetry(packet);
  }
}

void handleFrame(const ecoflow::EncFrame& frame) {
  if (frame.type == ecoflow::FrameType::kCommand) {
    handleCommand(frame.payload);
    return;
  }
  if (stage == Stage::PublicKey || stage == Stage::KeyInfo || stage == Stage::Finished) {
    return;
  }
  std::vector<uint8_t> decrypted = decryptIncoming(frame.payload.data(), frame.payload.size());
  if (decrypted.empty()) {
    packetErrors++;
    bridgePrintln("Empfang: Entschluesselung fehlgeschlagen.");
    return;
  }
  size_t offset = 0;
  while (offset + 18 <= decrypted.size() && stage != Stage::Finished) {
    const size_t length = 18 + decrypted[offset + 2] + (decrypted[offset + 3] << 8);
    if (length > decrypted.size() - offset) {
      packetErrors++;
      break;
    }
    ecoflow::Packet packet;
    if (!ecoflow::decodePacketV2(decrypted.data() + offset, length, packet)) {
      packetErrors++;
      bridgePrintf("Empfang: V2-Paket ungueltig, Version=0x%02X Laenge=%u\n",
                    decrypted[offset + 1], static_cast<unsigned>(length));
      break;
    }
    handlePacket(packet);
    offset += length;
  }
}

void processReceiveBuffer() {
  // Unvollstaendige Rahmen bleiben bis zur naechsten BLE-Meldung gepuffert.
  while (receiveBuffer.size() >= 2 && stage != Stage::Finished) {
    if (receiveBuffer[0] != 0x5A || receiveBuffer[1] != 0x5A) {
      receiveBuffer.erase(receiveBuffer.begin());
      continue;
    }
    if (receiveBuffer.size() < 6) {
      return;
    }
    const size_t lengthField = receiveBuffer[4] + (receiveBuffer[5] << 8);
    if (lengthField < 2 || lengthField > 4096) {
      receiveBuffer.erase(receiveBuffer.begin());
      continue;
    }
    const size_t frameSize = lengthField + 6;
    if (receiveBuffer.size() < frameSize) {
      return;
    }
    ecoflow::EncFrame frame;
    const bool valid = ecoflow::decodeEncPacket(receiveBuffer.data(), frameSize, frame);
    if (!valid) {
      packetErrors++;
      receiveBuffer.erase(receiveBuffer.begin());
      continue;
    }
    receiveBuffer.erase(receiveBuffer.begin(), receiveBuffer.begin() + frameSize);
    handleFrame(frame);
  }
}

void refreshState() {
  values.connected = stage == Stage::Ready && client != nullptr && client->isConnected();
  values.userStopped = userStopped;
  values.charge = reportedChargeWatts; values.original = originalChargeWatts;
  values.pending = pendingChargeWatts; values.packets = telemetryCount; values.errors = packetErrors;
  const char* phase = "Beendet";
  if (connecting) phase = "Suche / Verbinden";
  else switch (stage) {
    case Stage::PublicKey: phase = "Schluesselaustausch"; break;
    case Stage::KeyInfo: phase = "Sitzungsschluessel"; break;
    case Stage::AuthStatus: phase = "Anmeldestatus"; break;
    case Stage::Authentication: phase = "Anmeldung"; break;
    case Stage::Ready: phase = "Verbunden"; break;
    default: phase = userStopped ? "Manuell beendet" : "Warte auf Wiederverbindung"; break;
  }
  strlcpy(values.phase, phase, sizeof(values.phase));
  values.cpuMHz = getCpuFrequencyMhz();
  bridgeSetState(values);
}
struct StateGuard { ~StateGuard() { refreshState(); } };

}  // namespace bluetooth

using namespace bluetooth;

// ============================================================================
// TESTSTART OHNE NEUSTART DES USB-CONTROLLERS
// ============================================================================
static void startBluetoothTest() {
  if (!ECOFLOW_USER_ID[0] || strlen(ECOFLOW_SERIAL) != 16 || !ECOFLOW_BLE_ADDRESS[0]) {
    finishTest("BLE-Konfiguration fehlt. Zugangsdaten.h vervollstaendigen."); return;
  }
  // Vor jeder Initialisierung pruefen, auch nach ENDE, Fehler oder abgebrochenem OTA.
  if (!setWiFiForBluetooth(true)) {
    finishTest("BLE-Start verschoben: WLAN-Modem-Sleep konnte nicht aktiviert werden."); return;
  }
  stage = Stage::Finished;
  connecting = true;
  values = BridgeState{};
  refreshState();
  detectedTarget.reset();
  detectedEncryptionType = -1;
  targetSerialConflict = false;
  scanEvents = 0;
  reportedAdvertisements.clear();
  receiveBuffer.clear();
  receiveOverflow.store(false);
  telemetryCount = 0;
  packetErrors = 0;
  reportedChargeWatts = -1;
  originalChargeWatts = -1;
  pendingChargeWatts = -1;
  setCpuFrequencyMhz(160);
  bridgePrintf("\nEcoFlow BLE Test V%s - DELTA 2 Max\n", v_gen);
  printChipTemperature();
  bridgePrintln("EcoFlow-App fuer diesen Test schliessen.");
  if (receiveStream == nullptr) {
    receiveStream = xStreamBufferCreate(8192, 1);
  } else {
    xStreamBufferReset(receiveStream);
  }
  if (receiveStream == nullptr) {
    finishTest("Empfangspuffer konnte nicht angelegt werden.");
    return;
  }
  receiveBuffer.reserve(4608);
  // Das neue Objekt ersetzt den bibliotheksinternen Clientzeiger vor BLE-init.
  bridgePrintf("BLE-START: WLAN-Modem-Sleep aktiv | Heap=%u Bytes\n", ESP.getFreeHeap());
  client = BLEDevice::createClient();
  BLEDevice::init("EcoFlow-Test");
  BLEDevice::setMTU(185);
  BLEScan* scan = BLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(99);
  // Duplikate zulassen: Die BLE-Bibliothek behaelt sonst nur das erste Paket
  // je Adresse. Ein fruehes Namenspaket kann die Herstellerdaten verdecken.
  scan->setAdvertisedDeviceCallbacks(&targetScanCallbacks, true);
  for (unsigned attempt = 1; attempt <= 3 && !detectedTarget && !bridgePauseRequested(); attempt++) {
    scanEvents = 0;
    reportedAdvertisements.clear();
    bridgePrintf("SCANVERSUCH %u/3, 7 Sekunden ...\n", attempt);
    Serial.flush();
    const uint32_t scanStarted = millis();
    scan->start(7, false);
    bridgePrintf("SCAN ENDE: %lu ms, %u Werbepakete\n",
                  static_cast<unsigned long>(millis() - scanStarted), scanEvents);
    if (!detectedTarget) {
      delay(1000);
    }
  }
  if (bridgePauseRequested()) {
    finishTest("Bluetooth-Suche fuer Update beendet."); bridgeSetPaused(true); return;
  }
  if (targetSerialConflict) {
    finishTest("Adresse gefunden, aber Seriennummer abweichend. Scan-Ausgabe pruefen.");
    return;
  }
  if (!detectedTarget) {
    finishTest("DELTA nicht gefunden. Anzeige der DELTA aktivieren, App schliessen, RESET druecken.");
    return;
  }
  if (detectedEncryptionType >= 0 && detectedEncryptionType != 7) {
    bridgePrintf("Erkannter Verschluesselungstyp: %d\n", detectedEncryptionType);
    finishTest("Dieser Test erwartet EcoFlow-Verschluesselungstyp 7.");
    return;
  }
  if (detectedEncryptionType < 0) {
    bridgePrintln("Ziel anhand bekannter Adresse erkannt. Verwende zuvor ermittelten Verschluesselungstyp 7.");
  }
  bridgePrintf("ZIEL GEFUNDEN. Adresse=%s, RSSI=%d dBm\n",
                detectedTarget->getAddress().toString().c_str(), detectedTarget->getRSSI());
  BLEAdvertisedDevice target = *detectedTarget;
  if (!client->connect(&target)) {
    finishTest("BLE-Verbindung fehlgeschlagen.");
    return;
  }
  if (bridgePauseRequested()) {
    finishTest("Bluetooth fuer Update getrennt."); bridgeSetPaused(true); return;
  }
  scan->clearResults();
  client->setMTU(185);
  delay(300);
  bridgePrintf("VERBUNDEN. MTU=%u\n", client->getMTU());
  BLERemoteService* service = client->getService(BLEUUID("00000001-0000-1000-8000-00805f9b34fb"));
  if (service == nullptr) {
    finishTest("EcoFlow-Dienst fehlt.");
    return;
  }
  writeChannel = service->getCharacteristic(BLEUUID("00000002-0000-1000-8000-00805f9b34fb"));
  BLERemoteCharacteristic* notifyChannel = service->getCharacteristic(
      BLEUUID("00000003-0000-1000-8000-00805f9b34fb"));
  if (writeChannel == nullptr || notifyChannel == nullptr || !notifyChannel->canNotify()) {
    finishTest("EcoFlow-Kommunikationskanaele fehlen.");
    return;
  }
  if (bridgePauseRequested()) {
    finishTest("Bluetooth fuer Update getrennt."); bridgeSetPaused(true); return;
  }
  notifyChannel->registerForNotify(onNotification);
  if (!ecoflow::ecdhMakeKey(privateKey, publicKey)) {
    finishTest("Lokales ECDH-Schluesselpaar konnte nicht erzeugt werden.");
    return;
  }
  uint8_t request[42] = {0x01, 0x00};
  memcpy(request + 2, publicKey, sizeof(publicKey));
  enterStage(Stage::PublicKey);
  bridgePrintln("SCHLUESSELAUSTAUSCH: Oeffentlichen Schluessel senden ...");
  if (!sendCommand(request, sizeof(request))) {
    finishTest("Schluesselaustausch konnte nicht gestartet werden.");
  }
}

// ============================================================================
// EINMALIGER USB-START UND WIEDERHOLBARER BLUETOOTH-TEST
// ============================================================================
void beginTest() {
  startBluetoothTest();
}

// ============================================================================
// EMPFANG, MANUELLE BEFEHLE UND ZEITLIMIT
// ============================================================================
void pollTest() {
  StateGuard snapshot;
  if (bridgePauseRequested()) {
    if (client != nullptr) finishTest("Bluetooth fuer Firmware-Update / Neustart pausiert.");
    bridgeSetPaused(true);
    delay(10); return;
  }
  bridgeSetPaused(false);
  readSerialCommands();
  char command[32];
  if (bridgeTakeCommand(command, sizeof(command))) handleSerialCommand(String(command));
  if (startRequested) {
    startRequested = false;
    startBluetoothTest();
    return;
  }
  if (stage == Stage::Finished) {
    if (!userStopped && millis() - retryStarted >= BLE_RETRY_MS) startRequested = true;
    if (millis() - lastMessage >= 10000) {
      lastMessage = millis();
      printChipTemperature();
    }
    delay(100);
    return;
  }
  if (!client->isConnected()) {
    finishTest("BLE-Verbindung wurde vom Geraet getrennt.");
    return;
  }
  if (receiveOverflow.load()) {
    finishTest("Empfangspuffer uebergelaufen. Test abgebrochen.");
    return;
  }
  uint8_t chunk[256];
  size_t length;
  while ((length = xStreamBufferReceive(receiveStream, chunk, sizeof(chunk), 0)) > 0
         && stage != Stage::Finished) {
    receiveBuffer.insert(receiveBuffer.end(), chunk, chunk + length);
    processReceiveBuffer();
    if (receiveBuffer.size() > 4608) {
      finishTest("Empfangsrahmen zu gross. Test abgebrochen.");
    }
  }
  if (stage == Stage::Finished) {
    return;
  }
  if (stage != Stage::Ready && millis() - stageStarted > 15000) {
    bridgePrintf("Zeitlimit in Anmeldeschritt %u erreicht. Paketfehler=%lu\n",
                  static_cast<unsigned>(stage), static_cast<unsigned long>(packetErrors));
    finishTest("Anmeldung noch nicht abgeschlossen.");
    return;
  }
  if (stage == Stage::Ready && millis() - lastMessage >= 10000) {
    lastMessage = millis();
    bridgePrintf("Empfang aktiv. Messwertpakete=%lu, Paketfehler=%lu\n",
                  static_cast<unsigned long>(telemetryCount), static_cast<unsigned long>(packetErrors));
    printChipTemperature();
  }
  if (pendingChargeWatts >= 0 && millis() - chargeCommandStarted >= 15000) {
    bridgePrintf("ZEITLIMIT: Sollwert %d W noch nicht durch Geraetemeldung bestaetigt. Gemeldet=%d W\n",
                  pendingChargeWatts, reportedChargeWatts);
    pendingChargeWatts = -1;
  }
  delay(5);
}
