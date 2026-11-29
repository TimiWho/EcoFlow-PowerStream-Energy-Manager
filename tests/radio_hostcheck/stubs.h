#pragma once
#include <string>
#include <functional>
#include <cstdint>
#include <cstddef>
#include <atomic>
using String=std::string;
using WiFiEvent_t=int;
constexpr int ARDUINO_EVENT_WIFI_STA_GOT_IP=1, WIFI_STA=1, WL_CONNECTED=3;
constexpr int ESP_OK=0;
enum wifi_ps_type_t {WIFI_PS_NONE,WIFI_PS_MIN_MODEM};
enum esp_bt_controller_status_t {ESP_BT_CONTROLLER_STATUS_IDLE,ESP_BT_CONTROLLER_STATUS_ENABLED};
inline auto controllerStatus=ESP_BT_CONTROLLER_STATUS_IDLE;
inline auto radioMode=WIFI_PS_NONE;
inline bool driverError=false, pause=false;
inline int modeWrites=0;
inline auto esp_bt_controller_get_status(){return controllerStatus;}
inline int esp_wifi_set_ps(wifi_ps_type_t mode){++modeWrites;if(driverError)return -1;radioMode=mode;return ESP_OK;}
inline uint32_t millis(){return 100000;}
inline void bridgePrintln(const char*){}
template<class... T> void bridgePrintf(const char*,T...){}
inline bool bridgePauseRequested(){return pause;}
struct IP {String toString(){return "192.0.2.100";}};
struct FakeWiFi {
 bool sleep=false;int statusValue=0;std::function<void(int)> event;
 template<class T>void onEvent(T f){event=f;}
 void persistent(bool){}void mode(int){}void setHostname(const char*){}void setAutoReconnect(bool){}
 bool setSleep(bool enabled){if(enabled==sleep)return false;sleep=enabled;return esp_wifi_set_ps(enabled?WIFI_PS_MIN_MODEM:WIFI_PS_NONE)==ESP_OK;}
 int status(){return statusValue;}String SSID(){return "Test";}int channel(){return 6;}
 IP localIP(){return {};}IP subnetMask(){return {};}IP gatewayIP(){return {};}
};inline FakeWiFi WiFi;
struct WiFiMulti {void addAP(const char*,const char*){}void run(int){}};
inline const char* ak_ssid[]={"Test"};inline const char* ak_pass[]={"Test"};
inline const size_t ssid_count=1;
inline const char LanHost[]="esp32-ecoflow";
inline const uint32_t WIFI_RETRY_MS=10000;
