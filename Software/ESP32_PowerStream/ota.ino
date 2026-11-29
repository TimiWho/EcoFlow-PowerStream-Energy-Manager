/**
   @autor    TimiWho
   @version  1.0
   @created  25.11.2026
   @updated  25.11.2026 | ArduinoOTA parallel zum HTML-Upload
*/

//=================================================
// ArduinoOTA verwendet dasselbe bestehende Passwort wie der HTML-Upload.
void setup_ota() {
  ArduinoOTA.setHostname(LanHost);
  ArduinoOTA.setPassword(client_password);
  ArduinoOTA.setTimeout(10000);
  ArduinoOTA.setRebootOnSuccess(false); // Neustart zentral, nach MQTT-Offline-Meldung.
  ArduinoOTA.onStart([]() {
    if (ArduinoOTA.getCommand() != U_FLASH || !prepareUpdate()) {
      Update.abort();
      bridgePrintln("ArduinoOTA abgelehnt. Nur Firmware und ein Update gleichzeitig.");
    }
  });
  ArduinoOTA.onProgress([](unsigned current, unsigned total) { updateProgress(current, total); });
  ArduinoOTA.onEnd([]() { endUpdate(true); });
  ArduinoOTA.onError([](ota_error_t error) {
    bridgePrintf("ArduinoOTA Fehler %u\n", static_cast<unsigned>(error));
    // Falsches Passwort darf keine laufende HTML-Update-Sitzung abbrechen.
    if (error != OTA_AUTH_ERROR) endUpdate(false);
  });
  ArduinoOTA.begin();
}

void poll_ota() { ArduinoOTA.handle(); }
