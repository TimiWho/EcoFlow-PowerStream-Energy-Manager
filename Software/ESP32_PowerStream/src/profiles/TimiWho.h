/**
   @autor    TimiWho
   @updated  26.11.2026
   @created  25.11.2026
*/
#pragma once

//=================================================
// Standortprofil
// Build und Upload gelten nur fuer dieses Profil.
// python build <powerstream_TimiWho>        // Geraeteschluessel fuer device.json bei ArduinoOTA.
// python upload <bin>                  // Zuerst nur BIN, kein automatischer Upload.
// #define DEBUG
//=================================================
// ESP Wifi Network - neues Geraet bleibt DHCP.
// #define fixIP
byte IPEsp[] = {192, 0, 2, 10};      // Nur Platzhalter, keine feste IP vergeben.
byte IPGat[] = {192, 0, 2, 1};
byte IPSub[] = {255, 255, 255, 0};
