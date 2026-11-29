#include "stubs.h"
#include <cassert>
#include <iostream>
#include "multiwifi.cpp"
int main() {
 setup_wifi();assert(radioMode==WIFI_PS_MIN_MODEM);
 // Arduino 2.0.17 liefert false bei bereits gesetztem Modus: das ist kein Treiberfehler.
 assert(setWiFiForBluetooth(true));
 controllerStatus=ESP_BT_CONTROLLER_STATUS_ENABLED;
 const int before=modeWrites;
 assert(!setWiFiForBluetooth(false));assert(modeWrites==before);assert(radioMode==WIFI_PS_MIN_MODEM);
 WiFi.statusValue=WL_CONNECTED;poll_wifi();assert(radioMode==WIFI_PS_MIN_MODEM);
 controllerStatus=ESP_BT_CONTROLLER_STATUS_IDLE;
 assert(setWiFiForBluetooth(false));assert(radioMode==WIFI_PS_NONE);
 // Ein WLAN-Got-IP-Ereignis waehrend OTA darf den bewusst gesetzten Modus nicht ueberschreiben.
 pause=true;WiFi.event(ARDUINO_EVENT_WIFI_STA_GOT_IP);poll_wifi();assert(radioMode==WIFI_PS_NONE);
 assert(setWiFiForBluetooth(true));pause=false;assert(radioMode==WIFI_PS_MIN_MODEM);
 driverError=true;assert(!setWiFiForBluetooth(true));driverError=false;assert(setWiFiForBluetooth(true));
 controllerStatus=ESP_BT_CONTROLLER_STATUS_ENABLED;WiFi.event(ARDUINO_EVENT_WIFI_STA_GOT_IP);poll_wifi();assert(radioMode==WIFI_PS_MIN_MODEM);
 std::cout<<"Funkmodus-Hostpruefung erfolgreich: Start, unveraenderter Modus, BLE-Sperre, OTA, Fehlerpfad und Reconnect.\n";
}
