#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <RotaryEncoder.h>
#include <RadioLib.h>
#include <WiFi.h>
#include <LittleFS.h>
#include "board_pins.h"
#include "web_admin.h"
#include "build_info.h"
#include "logger.h"

constexpr char VERSION[] = "0.1.0-alpha.11";
TFT_eSPI tft;
RotaryEncoder encoder(ENC_A, ENC_B, RotaryEncoder::LatchMode::TWO03);
SPIClass radioSPI(HSPI);
CC1101 radio = new Module(RF_CS, RF_GDO0, RADIOLIB_NC, RF_GDO2, radioSPI);
bool fsOK=false;
int radioStatus=-1, page=-1, selected=0, firstVisible=0;
constexpr int MENU_COUNT=8, VISIBLE_ROWS=6;
const char* menuItems[MENU_COUNT]={"Fernbedienungen","Scanner","Sniffer","Spektrum","Dateien","WLAN / OTA","Einstellungen","Systemstatus"};
bool rawKey=HIGH, stableKey=HIGH;
unsigned long keyChanged=0;
long lastPosition=0;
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
      tft.drawString(WebAdmin::isSetup()?"Setup: offener AP":"WLAN Client",8,84,2);
      tft.drawString(WebAdmin::network(),8,106,2);
      tft.drawString(WebAdmin::isSetup()?"Ohne WLAN-Passwort":"WebIF ohne Login",8,130,2);
      tft.drawString(WebAdmin::address(),8,178,2);
      tft.drawString(WebAdmin::isSetup()?"Browser: Setup":"Browser: WebIF",8,202,2);
    } else if(page==7) {
      tft.drawString("433.920 MHz",8,90,2);
      tft.drawString(radioStatus==0?"CC1101: OK":"CC1101: FEHLER",8,114,2);
      tft.drawString("LittleFS: "+String(fsOK?"OK":"FEHLER"),8,138,2);
      tft.drawString("WLAN: "+String(WebAdmin::isSetup()?"Setup":(WebAdmin::connected()?"Client":"Offline")),8,162,2);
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

void setup() {
  pinMode(POWER_EN,OUTPUT);digitalWrite(POWER_EN,HIGH);
  for(int p:{LCD_CS,SD_CS,RF_CS}){pinMode(p,OUTPUT);digitalWrite(p,HIGH);}
  pinMode(LCD_BL,OUTPUT);digitalWrite(LCD_BL,HIGH);
  Serial.begin(115200);delay(100);
  Serial.print(BuildInfo::report(VERSION));
  Logger::write("INFO",String("Firmware ")+VERSION+" gestartet");
  pinMode(ENC_KEY,INPUT_PULLUP);pinMode(USER_KEY,INPUT_PULLUP);
  tft.init();tft.setRotation(DISPLAY_ROTATION);
  pinMode(RF_SW1,OUTPUT);pinMode(RF_SW0,OUTPUT);
  digitalWrite(RF_SW1,HIGH);digitalWrite(RF_SW0,HIGH);
  radioSPI.begin(SPI_SCK_PIN,SPI_MISO_PIN,SPI_MOSI_PIN);
  radioStatus=radio.begin(433.92);
  if(radioStatus==0)radio.standby();
  Logger::write(radioStatus==0?"INFO":"ERROR","CC1101 init result="+String(radioStatus));
  // Never format automatically; preserve existing recordings on mount failure.
  fsOK=LittleFS.begin(false,"/littlefs",10,"littlefs");
  if(fsOK)LittleFS.mkdir("/signals");
  Logger::write(fsOK?"INFO":"ERROR",fsOK?"LittleFS eingebunden":"LittleFS mount fehlgeschlagen");
  WebAdmin::begin(fsOK,radioStatus,VERSION);
  Serial.printf("RF=%d FS=%d IP=%s\n",radioStatus,fsOK,WebAdmin::address().c_str());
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
  WebAdmin::tick();
  static bool previousSetup=WebAdmin::isSetup(), previousConnected=WebAdmin::connected();
  if(previousSetup!=WebAdmin::isSetup() || previousConnected!=WebAdmin::connected()){
    previousSetup=WebAdmin::isSetup();previousConnected=WebAdmin::connected();render();
  }
  delay(1);
}
