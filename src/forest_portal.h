#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include "meadow.h"
#include "portal_assets.h"
#include "simulation_asset.h"
namespace forestPortal {
static DNSServer dns;
static WebServer server(80);
static bool ready=false;
static void page(){
 server.sendHeader("Cache-Control","no-store");
 server.send_P(200,"text/html; charset=utf-8",PORTAL_HTML);
}
static void redirect(){
 server.sendHeader("Cache-Control","no-store");
 server.sendHeader("Location","http://192.168.4.1/",true);
 server.send(302,"text/plain","Open Forest Friends at http://192.168.4.1/");
}
static void status(){Serial.printf("Forest Friends portal: %s, clients %u, http://192.168.4.1/\n",ready?"ready":"unavailable",WiFi.softAPgetStationNum());}
static void begin(){
 WiFi.persistent(false);WiFi.mode(WIFI_AP);
 IPAddress ip(192,168,4,1),mask(255,255,255,0);
 if(!WiFi.softAPConfig(ip,ip,mask)||!WiFi.softAP("Forest Friends",nullptr,1,0,4)){
  Serial.println("Forest Friends Wi-Fi portal could not start");return;
 }
 dns.setTTL(30);dns.setErrorReplyCode(DNSReplyCode::NoError);
 if(!dns.start(53,"*",ip)){Serial.println("Captive DNS failed");return;}
 server.on("/",HTTP_GET,page);
 server.on("/simulation.html",HTTP_GET,[]{
  server.sendHeader("Content-Encoding","gzip");
  server.sendHeader("Cache-Control","public, max-age=3600");
  server.send_P(200,"text/html; charset=utf-8",(const char*)SIMULATION_GZ,sizeof(SIMULATION_GZ));
 });
 server.on("/style.css",HTTP_GET,[]{server.send_P(200,"text/css; charset=utf-8",PORTAL_CSS);});
 server.on("/app.js",HTTP_GET,[]{server.send_P(200,"application/javascript; charset=utf-8",PORTAL_JS);});
 server.on("/api/scene",HTTP_GET,[]{
  uint8_t data[8];meadowAudioState(data);
  server.sendHeader("Cache-Control","no-store");
  server.send_P(200,"application/octet-stream",(const char*)data,sizeof(data));
 });
 server.on("/favicon.ico",HTTP_GET,[]{server.send(204);});
 // Android, Apple, Windows and other HTTP connectivity checks land on the player.
 server.onNotFound(redirect);
 server.begin();ready=true;status();
}
static void poll(){if(ready){dns.processNextRequest();server.handleClient();}}
}
