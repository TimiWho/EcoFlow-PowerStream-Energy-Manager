#pragma once
#include <string>
#include <functional>
#include <map>
#include <cstdint>
#include <cstdio>
#include <cassert>
#define ESP32 1
#define ELEGANTOTA_USE_ASYNC_WEBSERVER 0
#define ELEGANTOTA_DEBUG_MSG(x)
#define ELEGANTOTA_DEBUG 0
#define UPDATE_DEBUG 0
#define U_FLASH 0
#define U_SPIFFS 100
#define UPDATE_SIZE_UNKNOWN 0xffffffff
#define HTTP_GET 0
#define HTTP_POST 1
#define ELEGANTOTA_WEBSERVER FakeWebServer
class String : public std::string {public:using std::string::string;String()=default;String(const std::string&s):std::string(s){}String(unsigned long v):std::string(std::to_string(v)){}void concat(const char*s){append(s);} };
using StreamString=String;
struct SerialClass{void setDebugOutput(bool){}template<class...Args>void printf(const char*,Args...){}};
inline SerialClass Serial;
inline uint32_t clockMs=0;
inline uint32_t millis(){return clockMs;}
struct ESPClass{void restart(){}};inline ESPClass ESP;
inline const uint8_t ELEGANT_HTML[1]={0};
enum OTA_Mode{OTA_MODE_FIRMWARE,OTA_MODE_FILESYSTEM};
enum UploadStatus{UPLOAD_FILE_START,UPLOAD_FILE_WRITE,UPLOAD_FILE_END,UPLOAD_FILE_ABORTED};
struct HTTPUpload{UploadStatus status=UPLOAD_FILE_START;String filename="firmware.bin";uint8_t buf[64]={1};size_t currentSize=16,totalSize=16;};
struct FakeWebServer{
 struct Route{std::function<void()> handler,upload;};std::map<std::string,Route> routes;
 HTTPUpload data;bool auth=true;int status=0;String body;std::map<std::string,String>args;
 void on(const char*path,int verb,std::function<void()>handler,std::function<void()>upload={}){routes[std::string(path)+std::to_string(verb)]={handler,upload};}
 bool authenticate(const char*,const char*){return auth;}void requestAuthentication(){status=401;}
 void send(int code,const char*,const char*text){status=code;body=text;}void sendHeader(const char*,const char*){}
 void send_P(int code,const char*,const char*,size_t){status=code;}
 bool hasArg(const char*name){return args.count(name);}String arg(const char*name){return args[name];}
 HTTPUpload& upload(){return data;}
 void get(const char*path){routes.at(std::string(path)+"0").handler();}
 void chunk(UploadStatus state){data.status=state;routes.at("/ota/upload1").upload();}
 void complete(){routes.at("/ota/upload1").handler();}
};
struct UpdateClass{bool running=false,error=false;size_t written=0;int begins=0;
 bool begin(size_t,int){running=true;error=false;written=0;begins++;return true;}
 bool setMD5(const char*){return true;}bool hasError(){return error;}bool isRunning(){return running;}
 size_t write(uint8_t*,size_t len){if(!running||error)return 0;written+=len;return len;}
 bool end(bool){if(!running||!written||error){error=true;running=false;return false;}running=false;return true;}
 void abort(){error=true;running=false;}void printError(String&s){s="update error";}
};inline UpdateClass Update;
class ElegantOTAClass{
public:
 ElegantOTAClass();void begin(FakeWebServer*,const char*,const char*);void setAuth(const char*,const char*);void clearAuth();void setAutoReboot(bool);void loop();
 void onStart(std::function<void()>);void onPrepare(std::function<bool()>);void onProgress(std::function<void(size_t,size_t)>);void onEnd(std::function<void(bool)>);
private:
 FakeWebServer*_server=nullptr;bool _authenticate=false;String _username,_password;bool _auto_reboot=true,_reboot=false,_uploadComplete=false;unsigned long _reboot_request_millis=0;String _update_error_str;unsigned long _current_progress_size=0;
 std::function<void()>preUpdateCallback;std::function<bool()>prepareUpdateCallback;std::function<void(size_t,size_t)>progressUpdateCallback;std::function<void(bool)>postUpdateCallback;
};
extern ElegantOTAClass ElegantOTA;
