#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <RotaryEncoder.h>
#include <RadioLib.h>
#include <WiFi.h>
#include <Preferences.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <Update.h>
#include <esp_system.h>
#include "board_pins.h"

constexpr char VERSION[] = "0.1.0-alpha.5";
TFT_eSPI tft;
RotaryEncoder encoder(ENC_A, ENC_B, RotaryEncoder::LatchMode::TWO03);
SPIClass radioSPI(HSPI);
CC1101 radio = new Module(RF_CS, RF_GDO0, RADIOLIB_NC, RF_GDO2, radioSPI);
WebServer web(80);
String secret, token, ssid;
Preferences prefs;
DNSServer dns;
bool setupMode=false, prefsOK=false;
String savedSSID, savedPassword;
unsigned long lostSince=0;
void render();
bool fsOK=false, wifiOK=false, uploadOK=false, otaOK=false;
int radioStatus=-1, page=-1, selected=0, firstVisible=0;
constexpr int MENU_COUNT=8, VISIBLE_ROWS=6;
const char* menuItems[MENU_COUNT]={"Fernbedienungen","Scanner","Sniffer","Spektrum","Dateien","WLAN / OTA","Einstellungen","Systemstatus"};
bool rawKey=HIGH, stableKey=HIGH;
unsigned long keyChanged=0;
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
  if(setupMode){web.send(403,"text/plain","Setup only");return false;}
  if(web.authenticate("admin",secret.c_str())) return true;
  web.requestAuthentication();
  return false;
}
bool allowed() {
  return !setupMode && web.authenticate("admin",secret.c_str()) && web.hasArg("token") && web.arg("token")==token;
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
  tft.drawString("T-Embedded CC1101",8,8,2);
  tft.drawString(VERSION,8,28,2);
  tft.drawFastHLine(8,50,154,TFT_DARKGREY);
  tft.setTextColor(TFT_WHITE,TFT_BLACK);
  if(page==-1) {
    for(int row=0;row<VISIBLE_ROWS;row++) {
      int index=firstVisible+row;
      if(index>=MENU_COUNT) break;
      int y=58+row*34;
      bool active=index==selected;
      tft.fillRoundRect(4,y,158,30,4,active?TFT_DARKGREEN:0x18E3);
      tft.setTextColor(active?TFT_WHITE:TFT_LIGHTGREY,active?TFT_DARKGREEN:0x18E3);
      tft.drawString(menuItems[index],10,y+7,2);
    }
    tft.setTextColor(TFT_LIGHTGREY,TFT_BLACK);
    tft.drawString(String(selected+1)+"/"+String(MENU_COUNT)+"  Druck: OK",8,266,2);
    tft.drawString("Drehen: Auswahl",8,284,2);
  } else {
    tft.drawString(menuItems[page],8,60,2);
    if(page==5) {
      tft.drawString(setupMode?"Setup: offener AP":"WLAN Client",8,84,2);
      tft.drawString(setupMode?ssid:savedSSID,8,106,2);
      if(!setupMode){
        tft.drawString("Web-Passwort:",8,130,2);
        tft.drawString(secret,8,152,2);
      } else {
        tft.drawString("Ohne WLAN-Passwort",8,130,2);
      }
      tft.drawString((setupMode?WiFi.softAPIP():WiFi.localIP()).toString(),8,178,2);
      tft.drawString(setupMode?"Browser: Setup":"Web-Login: admin",8,202,2);
    } else if(page==7) {
      tft.drawString("433.920 MHz",8,90,2);
      tft.drawString(radioStatus==0?"CC1101: OK":"CC1101: FEHLER",8,114,2);
      tft.drawString("LittleFS: "+String(fsOK?"OK":"FEHLER"),8,138,2);
      tft.drawString("WLAN: "+String(setupMode?"Setup":(WiFi.status()==WL_CONNECTED?"Client":"Offline")),8,162,2);
    } else if(page==4) {
      tft.drawString(fsOK?"LittleFS: OK":"LittleFS: FEHLER",8,90,2);
      if(fsOK) {
        tft.drawString("Belegt: "+String(LittleFS.usedBytes()/1024)+" KiB",8,114,2);
        tft.drawString("Gesamt: "+String(LittleFS.totalBytes()/1024)+" KiB",8,138,2);
      }
      tft.drawString("Verwaltung im WebIF",8,174,2);
    } else {
      tft.drawString("In Entwicklung",8,100,2);
      tft.drawString("Noch nicht aktiv",8,126,2);
    }
    tft.setTextColor(TFT_GREEN,TFT_BLACK);
    tft.drawString("Druck: Zurueck",8,284,2);
  }
  tft.setTextColor(TFT_GREEN,TFT_BLACK);
  tft.drawString("RF STANDBY",8,302,2);
}

String htmlEscape(const String& in) {
  String out;
  for(unsigned i=0;i<in.length();i++){
    switch(in[i]){
      case '&':out+="&amp;";break;case '<':out+="&lt;";break;
      case '>':out+="&gt;";break;case '"':out+="&quot;";break;
      case 39:out+="&#39;";break;default:out+=in[i];
    }
  }
  return out;
}
void startSetup(){
  MDNS.end();
  WiFi.disconnect(false,false);
  WiFi.mode(WIFI_AP_STA);
  wifiOK=WiFi.softAP(ssid.c_str());
  setupMode=true;
  if(wifiOK)dns.start(53,"*",WiFi.softAPIP());
}
bool connectStation(const String& name,const String& password){
  WiFi.begin(name.c_str(),password.c_str());
  unsigned long start=millis();
  while(WiFi.status()!=WL_CONNECTED && millis()-start<18000){delay(100);}
  return WiFi.status()==WL_CONNECTED;
}
void setupPortal(){
  String h="<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><title>T-Embedded CC1101 WLAN</title><style>body{background:#252525;color:#eee;font:16px sans-serif;max-width:440px;margin:20px auto;padding:16px}input,select,button{box-sizing:border-box;width:100%;padding:12px;margin:6px 0}button{background:#178844;color:white;border:0}</style><h1>T-Embedded CC1101</h1><h2>WLAN konfigurieren</h2><p>Offener Setup-AP. Nur in vertrauenswuerdiger Umgebung verwenden.</p><form method='post' action='/wifi/save'><label>Netzwerk</label><select onchange='document.getElementById(&quot;ssid&quot;).value=this.value'><option value=''>Bitte waehlen</option>";
  int n=WiFi.scanNetworks(false,true);
  for(int i=0;i<n;i++){
    String name=WiFi.SSID(i);
    if(name.length())h+="<option value='"+htmlEscape(name)+"'>"+htmlEscape(name)+" ("+String(WiFi.RSSI(i))+" dBm)</option>";
  }
  WiFi.scanDelete();
  h+="</select><label>SSID (auch manuell)</label><input id='ssid' name='ssid' maxlength='32' required><label>WLAN-Passwort</label><input name='password' type='password' maxlength='64'><button>Speichern und verbinden</button></form><a style='color:white' href='/'>Erneut suchen</a>";
  web.sendHeader("Cache-Control","no-store");
  web.send(200,"text/html",h);
}
void setupWeb() {
  web.on("/wifi/save",HTTP_POST,[]{
    if(!setupMode||!prefsOK||web.client().localIP()!=WiFi.softAPIP()){web.send(403,"text/plain","Setup nur ueber Setup-AP und mit NVS verfuegbar");return;}
    String name=web.arg("ssid"), password=web.arg("password");
    if(!name.length()||name.length()>32||password.length()>64){web.send(400);return;}
    if(!connectStation(name,password)){
      WiFi.disconnect(false,false);
      web.send(400,"text/html","Verbindung fehlgeschlagen. <a href='/'>Zurueck</a>");return;
    }
    // Store both values as one NVS blob to avoid partially updated credentials.
    String credentials=name+"\n"+password;
    if(prefs.putString("wifi",credentials)==0){web.send(500,"text/plain","NVS write failed");return;}
    savedSSID=name;savedPassword=password;
    if(fsOK){
      LittleFS.mkdir("/config");
      File f=LittleFS.open("/config/wifi.conf","w");
      if(f){f.println("hostname=cc1101");f.println("ssid="+name);f.println("credentials=NVS");f.close();}
    }
    web.send(200,"text/html","WLAN gespeichert. Verbinde dich mit deinem Heimnetz. IP: "+WiFi.localIP().toString()+" – cc1101.local");
    rebootAt=millis()+2000;
  });
  web.onNotFound([](){
    if(setupMode){web.sendHeader("Location","http://192.168.4.1/");web.send(302);}
    else web.send(404);
  });
  web.on("/",HTTP_GET,[]{
    if(setupMode){setupPortal();return;}
    if(!auth())return;
    String h="<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><title>T-Embedded CC1101</title><style>body{background:#101820;color:#eee;font:16px sans-serif;max-width:680px;margin:24px auto;padding:16px}a{color:#5ee0ae}input,button{margin:8px 0;max-width:100%}</style><h1>T-Embedded CC1101</h1><p>Version: "+String(VERSION)+" | CC1101: "+String(radioStatus)+"</p>";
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
  ssid="CC1101-Setup-"+String((uint32_t)ESP.getEfuseMac(),HEX).substring(0,6);
  prefsOK=prefs.begin("rfstudio",false);
  if(prefsOK){
    String credentials=prefs.getString("wifi","");
    int split=credentials.indexOf('\n');
    if(split>0){savedSSID=credentials.substring(0,split);savedPassword=credentials.substring(split+1);}
    String admin=prefs.getString("admin","");
    if(admin.length()>=16)secret=admin;
    else prefs.putString("admin",secret);
  }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("cc1101");
  if(digitalRead(USER_KEY)!=LOW && savedSSID.length() && connectStation(savedSSID,savedPassword)){
    wifiOK=true;setupMode=false;WiFi.setAutoReconnect(true);
    if(MDNS.begin("cc1101"))MDNS.addService("http","tcp",80);
  }else startSetup();
  if(wifiOK)setupWeb();
  Serial.printf("RF=%d FS=%d AP=%d IP=%s\n",radioStatus,fsOK,wifiOK,WiFi.softAPIP().toString().c_str());
  render();
}
void loop() {
  encoder.tick();
  long p=encoder.getPosition();
  if(p!=lastPosition) {
    long delta=p-lastPosition;
    lastPosition=p;
    if(page==-1) {
      selected=constrain(selected+(int)delta,0,MENU_COUNT-1);
      if(selected<firstVisible)firstVisible=selected;
      if(selected>=firstVisible+VISIBLE_ROWS)firstVisible=selected-VISIBLE_ROWS+1;
      render();
    }
  }
  bool key=digitalRead(ENC_KEY);
  if(key!=rawKey){rawKey=key;keyChanged=millis();}
  if(rawKey!=stableKey && millis()-keyChanged>=35) {
    stableKey=rawKey;
    if(stableKey==LOW) {
      page=page==-1?selected:-1;
      render();
    }
  }
  if(setupMode)dns.processNextRequest();
  if(wifiOK)web.handleClient();
  if(!setupMode){
    if(WiFi.status()==WL_CONNECTED)lostSince=0;
    else if(!lostSince)lostSince=millis();
    else if(millis()-lostSince>30000){startSetup();render();}
  }
  if(rebootAt && (int32_t)(millis()-rebootAt)>=0)ESP.restart();
  delay(1);
}
