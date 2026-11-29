#include "ElegantOTA.h"
#include <iostream>
int main(){
 FakeWebServer web;ElegantOTAClass ota;bool allow=true;int success=0,failed=0;
 ota.onPrepare([&]{return allow;});ota.onEnd([&](bool ok){if(ok)success++;else failed++;});ota.begin(&web,"admin","private");ota.setAutoReboot(false);
 web.auth=false;web.get("/ota/start");assert(web.status==401&&Update.begins==0);
 web.auth=true;allow=false;web.get("/ota/start");assert(web.status==409&&Update.begins==0);
 allow=true;web.get("/ota/start");assert(web.status==200&&Update.isRunning());
 web.chunk(UPLOAD_FILE_START);web.auth=false;web.chunk(UPLOAD_FILE_WRITE);assert(Update.written==0);
 web.auth=true;web.chunk(UPLOAD_FILE_WRITE);assert(Update.written==16);web.chunk(UPLOAD_FILE_END);web.complete();assert(web.status==200&&success==1);
 web.get("/ota/start");web.complete();assert(web.status==400&&failed==1&&!Update.isRunning());
 web.get("/ota/start");web.chunk(UPLOAD_FILE_START);web.chunk(UPLOAD_FILE_WRITE);web.chunk(UPLOAD_FILE_ABORTED);assert(failed==2&&!Update.isRunning());
 web.get("/ota/start");web.chunk(UPLOAD_FILE_START);web.chunk(UPLOAD_FILE_END);web.complete();assert(web.status==400&&failed==3);
 web.get("/ota/start");web.chunk(UPLOAD_FILE_START);web.chunk(UPLOAD_FILE_WRITE);web.chunk(UPLOAD_FILE_END);web.complete();assert(web.status==200&&success==2);
 std::cout<<"ElegantOTA-Hostpruefung erfolgreich: Auth, Update-Freigabe, alle Chunks geschuetzt, Erfolg, leeres/abgebrochenes Image und erneuter Versuch.\n";
}
