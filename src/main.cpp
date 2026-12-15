#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <RotaryEncoder.h>
#include <RadioLib.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <Update.h>
#include <esp_system.h>
#include "board_pins.h"

constexpr char VERSION[] = "0.1.0-alpha.1";
TFT_eSPI tft;
RotaryEncoder encoder(ENC_A, ENC_B, RotaryEncoder::LatchMode::TWO03);
SPIClass radioSPI(HSPI);
CC1101 radio = new Module(RF_CS, RF_GDO0, RADIOLIB_NC, RF_GDO2, radioSPI);
WebServer web(80);
String secret, token, ssid;
bool fsOK=false, wifiOK=false, uploadOK=false, otaOK=false;
int radioStatus=-1, page=0;
long lastPosition=0;
File incoming;
String incomingPath;
unsigned long rebootAt=0;

String randomHex() {
  char b[17];
  snprintf(b,sizeof(b),"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());
  return b;
}
bool auth() {
  if(web.authenticate("admin",secret.c_str())) return true;
  web.requestAuthentication();
  return false;
}
bool allowed() {
  return web.authenticate("admin",secret.c_str()) && web.hasArg("token") && web.arg("token")==token;
}
bool validName(const String& n) {
  if(!n.length() || n.length()>48 || n=="." || n=="..") return false;
  for(unsigned i=0;i<n.length();++i) {
    char c=n[i];
    if(!isalnum((unsigned char)c) && c!='_' && c!='-' && c!='.') return false;
  }
  return true;
}
String filePath(const String& n) { return "/signals/"+n; }

void render() {
  digitalWrite(RF_CS,HIGH);
  digitalWrite(SD_CS,HIGH);
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_GREEN,TFT_BLACK);
  tft.drawString("RF STUDIO",8,10,2);
  tft.drawString(VERSION,8,32,2);
  tft.drawFastHLine(8,54,154,TFT_DARKGREY);
  tft.setTextColor(TFT_WHITE,TFT_BLACK);
  if(page==0) {
    tft.drawString("433.920 MHz",8,68,2);
    tft.drawString(radioStatus==0?"CC1101: OK":"CC1101: FEHLER",8,92,2);
    tft.drawString("LittleFS: "+String(fsOK?"OK":"FEHLER"),8,116,2);
    tft.drawString("WLAN: "+String(wifiOK?"AP":"FEHLER"),8,140,2);
    tft.drawString("Drehen: WLAN",8,260,2);
  } else {
    tft.drawString("WLAN / Web-OTA",8,68,2);
    tft.drawString(ssid,8,94,2);
    tft.drawString("Passwort:",8,118,2);
    tft.drawString(secret,8,140,2);
    tft.drawString(WiFi.softAPIP().toString(),8,166,2);
    tft.drawString("Web-Login: admin",8,190,2);
    tft.drawString("Drehen: Status",8,260,2);
  }
  tft.setTextColor(TFT_GREEN,TFT_BLACK);
  tft.drawString("RF STANDBY",8,294,2);
}

void setupWeb() {
  web.on("/",HTTP_GET,[]{
    if(!auth())return;
    String h="<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><title>RF Studio</title><style>body{background:#101820;color:#eee;font:16px sans-serif;max-width:680px;margin:24px auto;padding:16px}a{color:#5ee0ae}input,button{margin:8px 0;max-width:100%}</style><h1>RF Studio</h1><p>Version: "+String(VERSION)+" | CC1101: "+String(radioStatus)+"</p>";
    if(fsOK) {
      h+="<p>LittleFS: "+String(LittleFS.usedBytes())+" / "+String(LittleFS.totalBytes())+" bytes</p><h2>Dateien</h2>";
      File dir=LittleFS.open("/signals");
      File f=dir.openNextFile();
      while(f) {
        String n=f.name();
        if(validName(n)) h+="<p>"+n+" ("+String(f.size())+" B) <a href='/download?name="+n+"'>Download</a> <form method='post' action='/delete?token="+token+"&name="+n+"'><button>Loeschen</button></form></p>";
        f=dir.openNextFile();
      }
      h+="<form method='post' enctype='multipart/form-data' action='/upload?token="+token+"'><input type='file' name='file' required><button>Upload</button></form>";
    }
    h+="<h2>Firmware OTA</h2><p>Nur passende firmware.bin verwenden.</p><form method='post' enctype='multipart/form-data' action='/ota?token="+token+"'><input type='file' name='firmware' required><button>Update</button></form>";
    web.send(200,"text/html",h);
  });
  web.on("/download",HTTP_GET,[]{
    if(!auth())return;
    String n=web.arg("name");
    if(!fsOK||!validName(n)){web.send(400);return;}
    File f=LittleFS.open(filePath(n),"r");
    if(!f){web.send(404);return;}
    web.sendHeader("Content-Disposition","attachment; filename="+n);
    web.streamFile(f,"application/octet-stream");
  });
  web.on("/delete",HTTP_POST,[]{
    if(!allowed()){web.send(403);return;}
    String n=web.arg("name");
    if(!fsOK||!validName(n)||!LittleFS.remove(filePath(n))){web.send(400);return;}
    web.sendHeader("Location","/");web.send(303);
  });
  web.on("/upload",HTTP_POST,[]{
    if(!allowed()){web.send(403);return;}
    web.send(uploadOK?200:400,"text/plain",uploadOK?"Saved":"Upload failed");
  },[]{
    HTTPUpload &u=web.upload();
    if(u.status==UPLOAD_FILE_START) {
      uploadOK=false; incomingPath="";
      if(allowed()&&fsOK&&validName(u.filename)&&!LittleFS.exists(filePath(u.filename))) {
        incomingPath=filePath(u.filename);
        incoming=LittleFS.open(incomingPath,"w");uploadOK=bool(incoming);
      }
    } else if(u.status==UPLOAD_FILE_WRITE && incoming) {
      if(incoming.write(u.buf,u.currentSize)!=u.currentSize)uploadOK=false;
    } else if(u.status==UPLOAD_FILE_END||u.status==UPLOAD_FILE_ABORTED) {
      if(u.status==UPLOAD_FILE_ABORTED)uploadOK=false;
      if(incoming)incoming.close();
      if(!uploadOK&&incomingPath.length())LittleFS.remove(incomingPath);
    }
  });
  web.on("/ota",HTTP_POST,[]{
    if(!allowed()){web.send(403);return;}
    web.send(otaOK?200:400,"text/plain",otaOK?"Update OK. Rebooting.":"Update failed");
    if(otaOK)rebootAt=millis()+1500;
  },[]{
    HTTPUpload &u=web.upload();
    if(u.status==UPLOAD_FILE_START) {
      otaOK=allowed()&&u.filename.endsWith(".bin")&&Update.begin(UPDATE_SIZE_UNKNOWN,U_FLASH);
    } else if(u.status==UPLOAD_FILE_WRITE&&otaOK) {
      if(Update.write(u.buf,u.currentSize)!=u.currentSize){Update.abort();otaOK=false;}
    } else if(u.status==UPLOAD_FILE_END&&otaOK) {
      otaOK=Update.end(true);
    } else if(u.status==UPLOAD_FILE_ABORTED) {
      Update.abort();otaOK=false;
    }
  });
  web.begin();
}

void setup() {
  pinMode(POWER_EN,OUTPUT);digitalWrite(POWER_EN,HIGH);
  for(int p:{LCD_CS,SD_CS,RF_CS}){pinMode(p,OUTPUT);digitalWrite(p,HIGH);}
  pinMode(LCD_BL,OUTPUT);digitalWrite(LCD_BL,HIGH);
  Serial.begin(115200);delay(100);
  pinMode(ENC_KEY,INPUT_PULLUP);pinMode(USER_KEY,INPUT_PULLUP);
  tft.init();tft.setRotation(DISPLAY_ROTATION);
  pinMode(RF_SW1,OUTPUT);pinMode(RF_SW0,OUTPUT);
  digitalWrite(RF_SW1,HIGH);digitalWrite(RF_SW0,HIGH);
  radioSPI.begin(SPI_SCK_PIN,SPI_MISO_PIN,SPI_MOSI_PIN);
  radioStatus=radio.begin(433.92);
  if(radioStatus==0)radio.standby();
#ifdef INITIAL_PROVISION
  fsOK=LittleFS.begin(true,"/littlefs",10,"littlefs");
#else
  fsOK=LittleFS.begin(false,"/littlefs",10,"littlefs");
#endif
  if(fsOK)LittleFS.mkdir("/signals");
  secret=randomHex();token=randomHex();
  ssid="RFStudio-"+String((uint32_t)ESP.getEfuseMac(),HEX).substring(0,6);
  WiFi.mode(WIFI_AP);
  wifiOK=WiFi.softAP(ssid.c_str(),secret.c_str());
  if(wifiOK)setupWeb();
  Serial.printf("RF=%d FS=%d AP=%d IP=%s\n",radioStatus,fsOK,wifiOK,WiFi.softAPIP().toString().c_str());
  render();
}
void loop() {
  encoder.tick();
  long p=encoder.getPosition();
  if(p!=lastPosition){lastPosition=p;page=1-page;render();}
  if(wifiOK)web.handleClient();
  if(rebootAt && (int32_t)(millis()-rebootAt)>=0)ESP.restart();
  delay(1);
}
