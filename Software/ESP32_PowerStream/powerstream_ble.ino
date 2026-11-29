/**
   @autor    TimiWho
   @version  1.0
   @created  26.11.2026
   @updated  27.11.2026 | NimBLE-Arduino 2.5.1 fuer HW51-Telemetrie und Moduswahl
   Referenz: rabits/ha-ef-ble 4c410ec; Type1Encryption / RawHeaderAssembler.
*/

namespace powerstream {
enum class Stage { Finished, AuthStatus, Authentication, Ready };
void snapshot();
void stop(const char* reason);
bool send(const ps::Packet& packet, bool withResponse);
void authenticate();
void handle(const ps::Packet& packet);
void processReceive();
void serialCommands();
void command(String text);

NimBLEClient* client = nullptr;
NimBLERemoteCharacteristic* writeChannel = nullptr;
MessageBufferHandle_t notifications = nullptr;
std::atomic<bool> overflow(false);
std::vector<uint8_t> received;
std::atomic<int> disconnectReason(-1);
std::atomic<unsigned> notificationCount(0), notificationBytes(0);
constexpr uint32_t BLE_CONNECT_TIMEOUT_MS = 6000;
constexpr uint32_t AUTH_REPLY_TIMEOUT_MS = 15000;
constexpr uint32_t RX_FRAGMENT_TIMEOUT_MS = 3000;
constexpr uint16_t MAX_MTU = 517;
uint16_t requestedMtu = MAX_MTU;
unsigned receivedFrames = 0, receivedNotifications = 0, skippedBytes = 0;
unsigned truncatedFrames = 0, readyFrameLogs = 0;
Stage stage = Stage::Finished;
BridgeState values;
bool stopped = false, connecting = false, startRequested = false;
bool channelWritesWithResponse = true;
int encryptionType = -1;
uint8_t key[16] = {}, ivBase[16] = {};
uint8_t authVersion = 3;
uint8_t authRetryVersion = 0; // 0: normaler Versuch, 2/3: einmalige Alternativversion
unsigned notificationsBeforeAuth = 0;
uint32_t stageAt = 0, retryAt = 0, wakeAt = 0, lastPacketAt = 0, printAt = 0, temperatureAt = 0;
uint32_t lastNotificationAt = 0;
uint32_t systemPrintAt = 0;
constexpr uint32_t MODE_CONFIRM_MS = 20000;
int pendingMode = -1;
uint32_t modeSentAt = 0;
char line[32] = {};
size_t lineLength = 0;
bool lineOverflow = false;

//=================================================
// Eine exakte private Seriennummer hat Vorrang; MAC allein waehlt kein Ziel.
int matchingEncryptionType(const NimBLEAdvertisedDevice& candidate) {
  if (POWERSTREAM_BLE_ADDRESS[0]
      && candidate.getAddress().toString() != POWERSTREAM_BLE_ADDRESS) return -1;
  for (uint8_t index = 0; index < candidate.getManufacturerDataCount(); ++index) {
    const std::string data = candidate.getManufacturerData(index);
    // Nicht aus Name/zu kurzen Werbepaketen auf den Verschluesselungstyp schliessen.
    if (data.size() < 25 || uint8_t(data[0]) != 0xB5 || uint8_t(data[1]) != 0xB5) continue;
    if (data.compare(3,16,POWERSTREAM_SERIAL) == 0) return (uint8_t(data[24])>>3)&7;
  }
  return -1;
}

class ClientCallbacks : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient*, int reason) override { disconnectReason.store(reason); }
};
ClientCallbacks clientCallbacks;

void snapshot() {
  values.connected = stage == Stage::Ready && client && client->isConnected();
  values.rxNotifications = notificationCount.load();
  values.rxFrames = receivedFrames;
  values.rxPending = received.size();
  values.rxTruncated = truncatedFrames;
  values.lastNotificationAt = lastNotificationAt;
  values.mtuRequested = requestedMtu;
  values.mtuNegotiated = client && client->isConnected() ? client->getMTU() : 0;
  values.userStopped = stopped; values.encryptionType = encryptionType;
  const char* phase = connecting ? "Suche / Verbinden"
    : stage == Stage::AuthStatus ? "Anmeldestatus"
    : stage == Stage::Authentication ? "Anmeldung"
    : stage == Stage::Ready ? "Verbunden"
    : stopped ? "Manuell beendet" : "Warte auf Wiederverbindung";
  strlcpy(values.phase,phase,sizeof(values.phase));
  if (!temperatureAt || millis()-temperatureAt >= 10000) {
    temperatureAt=millis(); values.temperature=temperatureRead();
  }
  values.cpuMHz = getCpuFrequencyMhz();
  bridgeSetState(values);
}

//=================================================
// Nur BLE beenden; Netzwerk/Upload laufen im anderen Task weiter.
void stop(const char* reason) {
  if (pendingMode >= 0) bridgePrintln("FEHLER: Moduswechsel nach BLE-Trennung unbestaetigt.");
  pendingMode = -1;
  stage = Stage::Finished; connecting = false; startRequested = false; retryAt = millis();
  bridgePrintln(reason);
  // Erst Host/Controller stoppen, dann Client, Scan-Objekt und GATT-Handles freigeben.
  // So kann kein spaeter Notify-Callback den Empfangspuffer des Neustarts fuellen.
  if (!NimBLEDevice::deinit(false)) {
    stopped = true;
    bridgePrintln("NimBLE konnte nicht beendet werden. RESET fuer einen neuen Versuch.");
    snapshot();
    return;
  }
  NimBLEDevice::deinit(true);
  client = nullptr; writeChannel = nullptr;
  received.clear(); memset(key,0,sizeof(key)); memset(ivBase,0,sizeof(ivBase));
  setCpuFrequencyMhz(80); snapshot();
  bridgePrintln("BLE BEENDET. START kommt weiterhin ueber Serial oder MQTT.");
}

//=================================================
// Type 1: nur der Teil nach den fuenf Klartext-Headerbytes wird verschluesselt.
bool crypt(bool encrypt, const uint8_t* input, size_t length, std::vector<uint8_t>& output) {
  if (!length || length%16 || length > 2080) return false;
  output.resize(length);
  uint8_t iv[16]; memcpy(iv,ivBase,sizeof(iv));
  mbedtls_aes_context aes; mbedtls_aes_init(&aes);
  int rc = encrypt ? mbedtls_aes_setkey_enc(&aes,key,128) : mbedtls_aes_setkey_dec(&aes,key,128);
  if (!rc) rc = mbedtls_aes_crypt_cbc(&aes,encrypt ? MBEDTLS_AES_ENCRYPT : MBEDTLS_AES_DECRYPT,length,iv,input,output.data());
  mbedtls_aes_free(&aes);
  if (rc) output.clear();
  return rc == 0;
}

bool send(const ps::Packet& packet, bool withResponse) {
  // BLE-Ausgang akzeptiert Status, Anmeldung, ACK und genau den Modusbefehl.
  if (!ps::permittedTx(packet) || bridgePauseRequested()
      || !client || !client->isConnected() || !writeChannel) return false;
  std::vector<uint8_t> plain = ps::encodePlain(packet);
  if (plain.size() < 5) return false;
  std::vector<uint8_t> body(plain.begin()+5,plain.end());
  body.resize(((body.size()+15)/16)*16,0);
  std::vector<uint8_t> encrypted;
  if (!crypt(true,body.data(),body.size(),encrypted)) return false;
  plain.resize(5); plain.insert(plain.end(),encrypted.begin(),encrypted.end());
  const uint16_t mtu = client->getMTU();
  if (mtu <= 3) return false;
  const size_t chunk = std::min<size_t>(mtu-3,180);
  for (size_t at=0;at<plain.size();at+=chunk) {
    if (bridgePauseRequested() || !client->isConnected()) return false;
    if (!writeChannel->writeValue(plain.data()+at, std::min(chunk, plain.size()-at), withResponse)) {
      bridgePrintf("GATT-TX fehlgeschlagen: Befehl=0x%02X | Modus=%s | Trennung=%d\n",
                   packet.cmdId, withResponse ? "mit Antwort" : "ohne Antwort", disconnectReason.load());
      return false;
    }
    delay(10);
  }
  return client->isConnected();
}

void authenticate() {
  std::string material = std::string(POWERSTREAM_USER_ID)+POWERSTREAM_SERIAL;
  uint8_t digest[16];
  if (mbedtls_md5_ret(reinterpret_cast<const uint8_t*>(material.data()),material.size(),digest)) {
    stop("MD5 fuer Anmeldung fehlgeschlagen."); return;
  }
  ps::Packet packet; packet.version=authVersion; packet.cmdId=0x86;
  const char hex[]="0123456789ABCDEF";
  for (const auto b : digest) { packet.payload.push_back(hex[b>>4]); packet.payload.push_back(hex[b&15]); }
  memset(digest,0,sizeof(digest)); std::fill(material.begin(),material.end(),0);
  stage=Stage::Authentication; snapshot();
  notificationsBeforeAuth=notificationCount.load();
  bridgePrintf("ANMELDUNG: Anfrage V%u wird gesendet ...\n", authVersion);
  if (!send(packet, channelWritesWithResponse)) { stop("Anmeldepaket konnte nicht uebertragen werden."); return; }
  stageAt=millis();
  bridgePrintf("ANMELDUNG: GATT-TX OK, warte auf EcoFlow-Antwort (Start %lu ms) ...\n",
               static_cast<unsigned long>(stageAt));
}

void handle(const ps::Packet& packet) {
  if (packet.src != 0x35) return;
  if (stage != Stage::Ready && (packet.dst != 0x21 || packet.version == 0x13)) return;
  lastPacketAt=millis();
  if (stage == Stage::AuthStatus && packet.cmdSet == 0x35 && packet.cmdId == 0x89) {
    if (!authRetryVersion) authVersion=packet.version;
    bridgePrintf("ANMELDESTATUS: RX Befehl=0x%02X | V%u | %u Byte\n", packet.cmdId,
                 packet.version, static_cast<unsigned>(packet.payload.size()));
    authenticate(); return;
  }
  if (stage == Stage::Authentication && packet.cmdSet == 0x35 && packet.cmdId == 0x86) {
    if (packet.payload.size() != 1) {
      bridgePrintf("ANMELDUNG: Unerwartete Antwortlaenge (%u Byte).\n",
                   static_cast<unsigned>(packet.payload.size()));
      return;
    }
    if (packet.payload[0] != 0) {
      bridgePrintf("ANMELDUNG: EcoFlow-Antwortcode=0x%02X\n", packet.payload[0]);
      stopped=true; stop("ANMELDUNG ABGELEHNT. Benutzer-ID und Zielzuordnung pruefen; START fuer neuen Versuch."); return;
    }
    authRetryVersion=0;
    stage=Stage::Ready; wakeAt=millis(); snapshot();
    bridgePrintln("ANMELDUNG OK. LESETEST aktiv; keine Leistungs- oder Modusbefehle.");
    return;
  }
  if (stage != Stage::Ready || packet.cmdSet != 0x14) return;
  if (packet.cmdId == 0x01) {
    ps::Heartbeat next;
    if (!ps::decodeProto(packet.payload.data(),packet.payload.size(),next)) { values.errors++; return; }
    if (!next.present[19] && !next.present[24] && !next.present[29] && !next.present[31] && !next.present[38]) return;
    // Abwesende Felder bleiben unbekannt; keine alten Einzelwerte kuenstlich verjuengen.
    values.heartbeat=next; values.telemetryAt=millis(); values.packets++;
    if (pendingMode >= 0 && next.present[50] && next.field[50] == unsigned(pendingMode)) {
      bridgePrintf("BESTAETIGT: PowerStream %s\n", pendingMode ? "SPEICHER" : "VERSORGUNG");
      pendingMode = -1;
    }
    if (millis()-printAt >= 5000) {
      printAt=millis();
      auto value = [&](unsigned field, double divisor, bool sign) -> String {
        if (!next.present[field]) return "--";
        const double raw=sign ? double(ps::signed32(next.field[field])) : double(next.field[field]);
        return String(raw/divisor,1);
      };
      bridgePrintf("MESSWERT: PV1=%s W | PV2=%s W | AC=%s W | Batterie=%s W | BMS-Akku=%s %% | Modus=%s\n",
        value(19,10,true).c_str(),value(24,10,true).c_str(),value(38,10,true).c_str(),
        value(29,10,true).c_str(),value(31,1,false).c_str(),
        next.present[50] && next.field[50] <= 1 ? (next.field[50] ? "Speicherprioritaet" : "Stromversorgungsprioritaet") : "unbekannt");
    }
  } else if (packet.cmdId == 0x04) {
    ps::SystemHeartbeat next;
    if (!ps::decodeSystemHeartbeat(packet.payload.data(), packet.payload.size(), next)) {
      values.errors++; return;
    }
    if (!next.hasValues()) return;
    values.systemHeartbeat = next; values.systemAt = millis(); values.systemPackets++;
    if (values.systemPackets == 1 || millis()-systemPrintAt >= 30000) {
      systemPrintAt = millis();
      bridgePrintf("SYSTEMWERTE: Rahmen 0x14/0x04 ausgewertet | Pakete=%lu\n",
                   static_cast<unsigned long>(values.systemPackets));
    }
  } else if (packet.cmdId == 0x88) {
    ps::Heartbeat powerPack;
    if (!ps::decodeProto(packet.payload.data(),packet.payload.size(),powerPack)
        || !powerPack.present[1] || powerPack.field[1] > 0xFFFFFFFFu) { values.errors++; return; }
    ps::Packet ack; ack.version=0x13; ack.dsrc=ack.ddst=0; ack.cmdSet=0x14; ack.cmdId=0x88;
    ack.payload.push_back(0x08); ps::appendVarint(ack.payload,uint32_t(powerPack.field[1]));
    if (!send(ack, channelWritesWithResponse)) { values.errors++; stop("PowerPack-ACK konnte nicht uebertragen werden."); }
  }
}

void onNotification(NimBLERemoteCharacteristic*, uint8_t* data, size_t length, bool) {
  notificationCount.fetch_add(1);
  notificationBytes.fetch_add(length);
  if (length && xMessageBufferSend(notifications,data,length,0) != length) overflow.store(true);
}

bool decodeReceived(const uint8_t* data, size_t length, ps::Packet& packet) {
  std::vector<uint8_t> body;
  if (!crypt(false, data+5, length-5, body)) return false;
  std::vector<uint8_t> plain(data, data+5);
  plain.insert(plain.end(), body.begin(), body.end());
  return ps::decodePlain(plain.data(), plain.size(), packet);
}

void processReceive() {
  while (received.size() >= 5 && stage != Stage::Finished) {
    if (!ps::headerValid(received.data(),received.size())) {
      received.erase(received.begin()); skippedBytes++; continue;
    }
    const size_t normalLength = ps::frameSize(received.data(), received.size());
    const size_t sentinelLength = ps::sentinelFrameSize(received.data(), received.size());
    size_t length = normalLength;
    ps::Packet packet;
    bool valid = false;
    if (sentinelLength && sentinelLength < normalLength && received.size() >= sentinelLength) {
      valid = decodeReceived(received.data(), sentinelLength, packet);
      if (valid) length = sentinelLength;
    }
    if (!valid) {
      if (received.size() < normalLength) return;
      valid = decodeReceived(received.data(), normalLength, packet);
    }
    if (!valid) {
      // Ein abgeschnittener Rahmen kann gefolgt vom Beginn eines neuen kommen.
      // Nach CRC-Fehler nur das alte Startbyte verwerfen, den Rest erneut suchen.
      received.erase(received.begin()); skippedBytes++; values.errors++;
      if (stage != Stage::Ready && values.errors <= 4)
        bridgePrintf("BLE-RAHMEN verworfen: erwartet=%u Byte | gepuffert=%u Byte | CRC/Format\n",
                     static_cast<unsigned>(length), static_cast<unsigned>(received.size()+1));
      continue;
    }
    received.erase(received.begin(),received.begin()+length);
    receivedFrames++;
    if ((stage != Stage::Ready && receivedFrames <= 4) || (stage == Stage::Ready && readyFrameLogs < 6)) {
      if (stage == Stage::Ready) readyFrameLogs++;
      bridgePrintf("BLE-RX: V%u | Quelle=0x%02X | Ziel=0x%02X | Befehl=0x%02X/0x%02X | %u Byte\n",
                   packet.version, packet.src, packet.dst, packet.cmdSet, packet.cmdId,
                   static_cast<unsigned>(packet.payload.size()));
    }
    handle(packet);
  }
}

void appendNotification(const uint8_t* data, size_t count) {
  // Ein gueltiger Header an einer neuen Notification ersetzt einen alten,
  // unvollstaendigen Rahmen. Fortsetzungen ohne Header bleiben im Strom.
  if (ps::headerValid(data, count) && !received.empty()) {
    if (ps::headerValid(received.data(), received.size())) {
      truncatedFrames++;
      values.errors++;
      if (truncatedFrames <= 4)
        bridgePrintf("BLE-RAHMEN unvollstaendig: %u Byte verworfen, neuer Rahmenkopf erkannt.\n",
                     static_cast<unsigned>(received.size()));
    } else skippedBytes += received.size();
    received.clear();
  }
  received.insert(received.end(), data, data+count);
  processReceive();
}

void recoverPending() {
  if (received.empty()) return;
  const size_t expected = ps::frameSize(received.data(), received.size());
  if (expected) {
    truncatedFrames++;
    values.errors++;
    if (truncatedFrames <= 4)
      bridgePrintf("BLE-RX LUECKE: %u von %u Byte, 3 s ohne Fortsetzung.\n",
                   static_cast<unsigned>(received.size()), static_cast<unsigned>(expected));
  }
  // Nach der Empfangspause kann ein vollstaendiger spaeterer Rahmen im Rest
  // liegen. Nur einen pruefbaren Rahmen des PowerStream wieder einreihen.
  for (size_t offset = 1; offset+5 <= received.size(); ++offset) {
    const uint8_t* start = received.data()+offset;
    const size_t available = received.size()-offset;
    const size_t normalLength = ps::frameSize(start, available);
    if (!normalLength) continue;
    const size_t shortLength = ps::sentinelFrameSize(start, available);
    ps::Packet packet;
    const bool verified = (shortLength && shortLength < normalLength && shortLength <= available
                           && decodeReceived(start, shortLength, packet))
                       || (normalLength <= available && decodeReceived(start, normalLength, packet));
    if (!verified || packet.src != 0x35 || packet.dst != 0x21) continue;
    skippedBytes += offset;
    received.erase(received.begin(), received.begin()+offset);
    processReceive();
    return;
  }
  skippedBytes += received.size();
  received.clear();
}

void requestSupplyMode(bool storage) {
  if (stage != Stage::Ready || !values.telemetryAt || millis() - values.telemetryAt > VALUE_FRESH_MS
      || !values.heartbeat.present[50] || values.heartbeat.field[50] > 1) {
    bridgePrintln("FEHLER: Aktive BLE-Verbindung und aktueller PowerStream-Modus erforderlich.");
    return;
  }
  if (pendingMode >= 0) {
    bridgePrintln("FEHLER: Ein Moduswechsel wartet auf Bestaetigung.");
    return;
  }
  if (values.heartbeat.field[50] == unsigned(storage)) {
    bridgePrintf("BESTAETIGT: PowerStream %s\n", storage ? "SPEICHER" : "VERSORGUNG");
    return;
  }
  ps::Packet packet;
  packet.version = 0x13; packet.dsrc = packet.ddst = 0;
  packet.cmdSet = 0x14; packet.cmdId = 0x82;
  packet.payload = {0x08, uint8_t(storage)};
  if (!send(packet, channelWritesWithResponse)) {
    bridgePrintln("FEHLER: PowerStream-Moduswechsel konnte nicht gesendet werden.");
    return;
  }
  pendingMode = storage;
  modeSentAt = millis();
  bridgePrintln("MODUSWECHSEL GESENDET: Warte auf PowerStream-Rueckmeldung.");
}

void command(String text) {
  text.trim(); text.toUpperCase(); if (!text.length()) return;
  if (const uint16_t mtu = mtuFromCommand(text)) {
    // Die ATT-MTU wird nur beim Aufbau einer neuen BLE-Sitzung ausgehandelt.
    if (client) stop("BLE fuer MTU-Vergleich getrennt.");
    requestedMtu=mtu; authRetryVersion=0; stopped=false; startRequested=true;
    snapshot();
    bridgePrintf("BLE-MTU: %u angefordert, neue BLE-Verbindung wird aufgebaut.\n", requestedMtu);
    return;
  }
  if (text == "START") {
    if (stage == Stage::Finished && !connecting) {
      authRetryVersion=0; stopped=false; startRequested=true;
    }
    else bridgePrintln("BLE-Test laeuft bereits. ENDE trennt die Verbindung.");
  } else if (text == "SPEICHER" || text == "VERSORGUNG") { requestSupplyMode(text == "SPEICHER"); }
  else if (text == "ENDE") { authRetryVersion=0; stopped=true; stop("Test auf Benutzerbefehl beendet."); }
  else if (text == "STATUS") {
    bridgePrintf("STATUS: BLE=%s | Pakete=%lu | Fehler=%lu | Datenalter=%lu s\n",
      stage == Stage::Ready ? "angemeldet" : "nicht angemeldet",
      static_cast<unsigned long>(values.packets),static_cast<unsigned long>(values.errors),
      values.telemetryAt ? static_cast<unsigned long>((millis()-values.telemetryAt)/1000) : 0UL);
  } else if (text == "HELP" || text == "HILFE")
    bridgePrintln("SERIAL: START | ENDE | STATUS | SPEICHER | VERSORGUNG | MTU128 | MTU185 | MTU517 | HILFE.");
  else bridgePrintln("SERIAL: Unbekannter Befehl. HILFE zeigt die erlaubten Befehle.");
}

void serialCommands() {
  while (Serial.available()) {
    const char c=Serial.read();
    if (c == '\r' || c == '\n') {
      if (lineOverflow) bridgePrintln("Befehl zu lang.");
      else { line[lineLength]=0; command(String(line)); }
      lineLength=0; lineOverflow=false;
    } else if (lineLength < sizeof(line)-1) line[lineLength++]=c;
    else lineOverflow=true;
  }
}
} // namespace powerstream

//=================================================
// Begrenzter Scan und exakte Zuordnung; MAC wird aus Herstellerdaten gelernt.
static void startBluetoothTest() {
  using namespace powerstream;
  if (!POWERSTREAM_USER_ID[0] || strlen(POWERSTREAM_SERIAL) != 16 || strncmp(POWERSTREAM_SERIAL,"HW51",4)) {
    stopped=true; stop("PowerStream-Konfiguration fehlt. Seriennummer und Benutzer-ID privat eintragen."); return;
  }
  if (!setWiFiForBluetooth(true)) { stop("BLE-Start verschoben: WLAN-Modem-Sleep fehlt."); return; }
  stage=Stage::Finished; connecting=true; values=BridgeState{}; encryptionType=-1;
  received.clear(); overflow.store(false);
  authVersion=authRetryVersion ? authRetryVersion : 3;
  notificationCount.store(0); notificationBytes.store(0);
  receivedFrames=receivedNotifications=skippedBytes=truncatedFrames=readyFrameLogs=0;
  lastNotificationAt=0;
  setCpuFrequencyMhz(160); snapshot();
  if (!notifications) notifications=xMessageBufferCreate(8192); else xMessageBufferReset(notifications);
  if (!notifications) { stopped=true; stop("BLE-Empfangspuffer fehlt."); return; }
  received.reserve(4608);
  if (!NimBLEDevice::init("PowerStream-Test") || !NimBLEDevice::setMTU(requestedMtu)) {
    stop("NimBLE-Start oder lokale MTU fehlgeschlagen."); return;
  }
  auto* scan = NimBLEDevice::getScan();
  scan->setActiveScan(true); scan->setInterval(100); scan->setWindow(99);
  NimBLEAddress targetAddress;
  int targetRssi = 0;
  bridgePrintln("NimBLE: PowerStream suchen. EcoFlow-App fuer den BLE-Test schliessen.");
  for (unsigned attempt=1; attempt<=3 && encryptionType<0 && !bridgePauseRequested(); ++attempt) {
    // Bei gut sichtbarem Ziel schneller verbinden, bei seltener Werbung weitersuchen.
    const unsigned duration = attempt == 1 ? 3 : 7;
    bridgePrintf("SCANVERSUCH %u/3, %u Sekunden ...\n", attempt, duration);
    const auto results = scan->getResults(duration * 1000, false);
    for (const auto* candidate : results) {
      if (!candidate->isConnectable()) continue;
      const int type = matchingEncryptionType(*candidate);
      if (type < 0) continue;
      targetAddress = candidate->getAddress();
      targetRssi = candidate->getRSSI();
      encryptionType = type;
      break;
    }
    scan->clearResults();
    if (encryptionType < 0 && !bridgePauseRequested()) delay(500);
  }
  if (bridgePauseRequested()) { stop("Suche fuer Update beendet."); return; }
  if (encryptionType < 0) {
    stop("PowerStream nicht gefunden. Ziel-Seriennummer (O/0), Versorgung und App pruefen."); return;
  }
  bridgePrintf("ZIEL GEFUNDEN: BLE=%s | RSSI=%d | Verschluesselungstyp=%d\n",
               targetAddress.toString().c_str(), targetRssi, encryptionType);
  if (encryptionType != 1) {
    stopped=true; stop("Dieser erste HW51-Test unterstuetzt nur Type 1. Scan-Ausgabe fuer Erweiterung senden."); return;
  }
  const std::string serial(POWERSTREAM_SERIAL), reverse(serial.rbegin(),serial.rend());
  if (mbedtls_md5_ret(reinterpret_cast<const uint8_t*>(serial.data()),serial.size(),key)
      || mbedtls_md5_ret(reinterpret_cast<const uint8_t*>(reverse.data()),reverse.size(),ivBase)) {
    stopped=true; stop("Sitzungsschluessel konnte nicht vorbereitet werden."); return;
  }
  client = NimBLEDevice::createClient();
  if (!client) { stop("NimBLE-Client konnte nicht erstellt werden."); return; }
  disconnectReason.store(-1);
  client->setClientCallbacks(&clientCallbacks, false);
  client->setConnectTimeout(BLE_CONNECT_TIMEOUT_MS);
  bridgePrintf("BLE-LINK: Adresstyp=%u | verbindbare Werbung=ja\n", static_cast<unsigned>(targetAddress.getType()));
  const uint32_t connectStarted = millis();
  // connect tauscht die MTU einmal aus und wartet auf den BLE-Link.
  if (!client->connect(targetAddress)) {
    bridgePrintf("NimBLE-Verbindung fehlgeschlagen: Status=%d | Trennung=%d | %lu ms\n",
                 client->getLastError(), disconnectReason.load(),
                 static_cast<unsigned long>(millis()-connectStarted));
    stop("BLE-LINK beendet. Neuer Versuch nach 30 Sekunden oder per START.");
    return;
  }
  bridgePrintln("VERBUNDEN. BLE-Link steht, GATT-Dienste werden ermittelt ...");
  delay(300);
  if (bridgePauseRequested()) { stop("Verbindung fuer Update beendet."); return; }
  auto* service=client->getService(NimBLEUUID("00000001-0000-1000-8000-00805f9b34fb"));
  if (!service) { stop("PowerStream-GATT-Dienst fehlt."); return; }
  writeChannel=service->getCharacteristic(NimBLEUUID("00000002-0000-1000-8000-00805f9b34fb"));
  auto* notify=service->getCharacteristic(NimBLEUUID("00000003-0000-1000-8000-00805f9b34fb"));
  if (!writeChannel || !notify || !notify->canNotify() || !(writeChannel->canWrite() || writeChannel->canWriteNoResponse())) {
    stop("PowerStream-GATT-Kanaele fehlen."); return;
  }
  channelWritesWithResponse = !writeChannel->canWriteNoResponse();
  if (!notify->getDescriptor(NimBLEUUID(uint16_t(0x2902)))) {
    stop("GATT: Deskriptor zum Aktivieren der Notifications fehlt."); return;
  }
  if (!notify->subscribe(true, onNotification, true)) {
    stop("GATT: Notifications konnten nicht aktiviert werden."); return;
  }
  bridgePrintf("GATT NimBLE: MTU=%u (angefordert %u) | Schreiben=%s | Notifications abonniert\n",
               client->getMTU(), requestedMtu, channelWritesWithResponse ? "mit Antwort" : "ohne Antwort");
  stage=Stage::AuthStatus; connecting=false; snapshot();
  ps::Packet status; status.version=3;
  bridgePrintln("GATT bereit. Anmeldestatus anfordern ...");
  if (!send(status, channelWritesWithResponse)) { stop("Anmeldestatus konnte nicht angefordert werden."); return; }
  stageAt=millis(); lastPacketAt=stageAt;
  bridgePrintln("ANMELDESTATUS: GATT-TX OK.");
}

void beginTest() { startBluetoothTest(); }
void pollTest() {
  using namespace powerstream;
  if (bridgePauseRequested()) {
    if (client) stop("Bluetooth fuer Update pausiert.");
    bridgeSetPaused(!NimBLEDevice::isInitialized() && esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_IDLE);
    delay(10); return;
  }
  bridgeSetPaused(false); serialCommands();
  char queued[32]; if (bridgeTakeCommand(queued,sizeof(queued))) command(String(queued));
  if (startRequested) { startRequested=false; startBluetoothTest(); return; }
  if (stage == Stage::Finished) {
    if (!stopped && millis()-retryAt >= BLE_RETRY_MS) startRequested=true;
    snapshot(); delay(100); return;
  }
  if (!client || !client->isConnected()) {
    bridgePrintf("NimBLE getrennt: Grund=%d\n", disconnectReason.load());
    stop("BLE-Verbindung zum PowerStream getrennt."); return;
  }
  if (overflow.exchange(false)) { stop("BLE-Empfangspuffer uebergelaufen."); return; }
  uint8_t chunk[MAX_MTU - 3]; size_t count;
  while (stage != Stage::Finished && (count=xMessageBufferReceive(notifications,chunk,sizeof(chunk),0))) {
    receivedNotifications++;
    lastNotificationAt=millis();
    if (stage != Stage::Ready && receivedNotifications <= 6) {
      if (count >= 5 && chunk[0] == 0xAA) {
        const unsigned payloadSize = unsigned(chunk[2]) | (unsigned(chunk[3]) << 8);
        bridgePrintf("BLE-NOTIFY: %u Byte | Kopf V%u | Nutzlaenge=%u | Kopf-CRC=%s | Rahmenlaenge=%u\n",
                     static_cast<unsigned>(count), chunk[1], payloadSize,
                     ps::crc8(chunk,4) == chunk[4] ? "OK" : "FEHLER",
                     static_cast<unsigned>(ps::frameSize(chunk,count)));
      } else {
        bridgePrintf("BLE-NOTIFY: %u Byte | ohne Rahmenkopf am Anfang\n", static_cast<unsigned>(count));
      }
    }
    appendNotification(chunk, count);
    if (received.size() > 4608) { stop("BLE-Rahmenpuffer zu gross."); return; }
  }
  if (stage == Stage::Finished) return;
  if (!received.empty() && millis()-lastNotificationAt >= RX_FRAGMENT_TIMEOUT_MS) recoverPending();
  if (stage == Stage::Finished) return;
  // Wie in der HW51-Referenz nach dem Status-Wake-up auch ohne Antwort anmelden.
  if (stage == Stage::AuthStatus && millis()-stageAt >= 400) authenticate();
  if (stage == Stage::Authentication && millis()-stageAt >= AUTH_REPLY_TIMEOUT_MS) {
    bridgePrintf("ANMELDUNG RX: %u Notifications | %u Byte | %u gueltige Rahmen | %lu Fehler | %u uebersprungen | %u Rest | %lu ms\n",
                 notificationCount.load(), notificationBytes.load(), receivedFrames,
                 static_cast<unsigned long>(values.errors), skippedBytes, static_cast<unsigned>(received.size()),
                 static_cast<unsigned long>(millis()-stageAt));
    bridgePrintf("ANMELDUNG RX-ZEIT: %u Notifications vor Anfrage | %u seit Anfrage\n",
                 notificationsBeforeAuth, notificationCount.load()-notificationsBeforeAuth);
    const size_t pendingLength = ps::frameSize(received.data(), received.size());
    if (pendingLength) {
      bridgePrintf("ANMELDUNG RX-REST: V%u | %u von %u Byte gepuffert\n", received[1],
                   static_cast<unsigned>(received.size()), static_cast<unsigned>(pendingLength));
    }
    if (!authRetryVersion) {
      authRetryVersion = authVersion == 3 ? 2 : 3;
      bridgePrintf("ZEITLIMIT: einmaliger neuer Verbindungsversuch mit V%u nach 30 Sekunden.\n", authRetryVersion);
      stop("Anmeldung ohne Bestaetigung."); return;
    }
    stopped=true; stop("ZEITLIMIT: Anmeldung nicht bestaetigt. START fuer neuen Versuch."); return;
  }
  if (pendingMode >= 0 && millis() - modeSentAt >= MODE_CONFIRM_MS) {
    pendingMode = -1;
    bridgePrintln("FEHLER: PowerStream-Moduswechsel ohne Bestaetigung.");
  }
  if (stage == Stage::Ready && millis()-wakeAt >= 30000) {
    wakeAt=millis(); ps::Packet status; status.version=authVersion;
    // Type-1-Vergleich nur im laufenden Lesetest. Das lokale Write-Ereignis
    // bestaetigt den Versand. Den Empfang pruefen wir ueber neue Messwertpakete.
    if (!send(status, false)) {
      stop("BLE-STATUSABFRAGE ohne GATT-Antwort: Versand fehlgeschlagen."); return;
    }
    bridgePrintf("BLE-STATUSABFRAGE ohne GATT-Antwort: lokal gesendet | Leistung=%lu | System=%lu | letzte Notification vor %lu s\n",
                 static_cast<unsigned long>(values.packets), static_cast<unsigned long>(values.systemPackets),
                 static_cast<unsigned long>((millis()-lastNotificationAt)/1000));
  }
  if (stage == Stage::Ready && millis()-lastPacketAt >= 90000) {
    bridgePrintf("BLE-RX-STAND: %u Notifications | %u Rahmen | %u unvollstaendig | %u Restbyte\n",
                 notificationCount.load(), receivedFrames, truncatedFrames, static_cast<unsigned>(received.size()));
    stop("90 Sekunden ohne gueltiges Geraetepaket."); return;
  }
  snapshot(); delay(5);
}
