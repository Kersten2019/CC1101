#include "display.h"
#include "scanner.h"
#include "encoder_led.h"
#include "board_pins.h"
#include "web_admin.h"
#include <TFT_eSPI.h>
#include <LittleFS.h>

namespace Display {
namespace {
TFT_eSPI tft;
constexpr int MENU_COUNT=MenuCount, VISIBLE_ROWS=VisibleRows;
const char* menuItems[MENU_COUNT]={"Fernbedienungen","Scanner","Sniffer","Spektrum","Dateien","WLAN / OTA","Einstellungen","Systemstatus"};

}
void begin(){
  pinMode(LCD_BL,OUTPUT);
  digitalWrite(LCD_BL,HIGH);
  tft.init();
  tft.setRotation(DISPLAY_ROTATION);
}
void render(const char* version,int page,int selected,int firstVisible,bool fsOK,int radioStatus,int settingsRow,bool editing,int scannerRow) {
  digitalWrite(RF_CS,HIGH);
  digitalWrite(SD_CS,HIGH);
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_GREEN,TFT_BLACK);
  tft.drawString("T-Embedded CC1101",8,8,2);
  tft.drawString(version,8,28,2);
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
    if(page==1) {
      updateScanner();
      const char* labels[3]={Scanner::state().running?"Scan stoppen":"Scan starten","Peak zuruecksetzen","Zurueck"};
      for(int i=0;i<3;i++){
        int y=192+i*29;
        uint16_t bg=scannerRow==i?TFT_DARKGREEN:0x18E3;
        tft.fillRoundRect(4,y,158,26,4,bg);
        tft.setTextColor(TFT_WHITE,bg);
        tft.drawString(labels[i],8,y+5,2);
      }
    } else if(page==5) {
      tft.drawString(WebAdmin::isSetup()?"Setup: offener AP":"WLAN Client",8,84,2);
      tft.drawString(WebAdmin::network(),8,106,2);
      tft.drawString(WebAdmin::isSetup()?"Ohne WLAN-Passwort":"WebIF ohne Login",8,130,2);
      tft.drawString(WebAdmin::address(),8,178,2);
      tft.drawString(WebAdmin::isSetup()?"Browser: Setup":"Browser: WebIF",8,202,2);
    } else if(page==6) {
      tft.drawString("Encoder RGB",8,84,2);
      String labels[3]={String("Farbe: ")+EncoderLED::name(),String("Helligkeit: ")+EncoderLED::brightness()+"%","Zurueck"};
      for(int i=0;i<3;i++){
        int y=110+i*34;
        uint16_t bg=settingsRow==i?(editing?TFT_BLUE:TFT_DARKGREEN):0x18E3;
        tft.fillRoundRect(4,y,158,30,4,bg);
        tft.setTextColor(TFT_WHITE,bg);
        tft.drawString(labels[i],8,y+7,2);
      }
      tft.drawRect(8,220,154,12,TFT_LIGHTGREY);
      tft.fillRect(10,222,150*EncoderLED::brightness()/100,8,TFT_GREEN);
      tft.setTextColor(TFT_LIGHTGREY,TFT_BLACK);
      tft.drawString(editing?"Drehen: Aendern":"Drehen: Auswahl",8,250,2);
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
    tft.drawString(page==6?(editing?"Druck: Speichern":"Druck: OK"):(page==1?"Druck: OK":"Druck: Zurueck"),8,284,2);
  }
  tft.setTextColor(TFT_GREEN,TFT_BLACK);
  tft.drawString(Scanner::state().running?"RF RX SCAN":"RF STANDBY",8,302,2);
}
void updateScanner(){
  const auto& s=Scanner::state();
  digitalWrite(RF_CS,HIGH);digitalWrite(SD_CS,HIGH);
  tft.fillRect(4,80,162,108,TFT_BLACK);
  tft.setTextColor(TFT_LIGHTGREY,TFT_BLACK);
  tft.drawString("433.050 - 434.790 MHz",8,80,2);
  tft.setTextColor(s.error?TFT_RED:TFT_GREEN,TFT_BLACK);
  tft.drawString(s.error?String("RF Fehler: ")+s.error:(s.running?"SCAN AKTIV":"Scan gestoppt"),8,98,2);
  tft.setTextColor(TFT_WHITE,TFT_BLACK);
  tft.drawString(s.valid?String(s.frequency/1000000.0,3)+" MHz":"--- MHz",8,116,2);
  tft.drawString(s.valid?String(s.rssi,1)+" dBm":"--- dBm",8,134,2);
  tft.setTextColor(TFT_GREEN,TFT_BLACK);
  tft.drawString(s.peakValid?String("Peak: ")+String(s.peak,1)+" dBm":"Peak: ---",8,152,2);
  tft.drawString(s.peakValid?String(s.peakFrequency/1000000.0,3)+" MHz":"--- MHz",8,170,2);
  tft.fillRect(4,300,162,20,TFT_BLACK);
  tft.drawString(s.running?"RF RX SCAN":"RF STANDBY",8,302,2);
}

}
