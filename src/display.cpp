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
TFT_eSprite spectrum(&tft);
constexpr int MENU_COUNT=MenuCount, VISIBLE_ROWS=VisibleRows;

// Font 2 is ASCII-only. Render German glyphs with a small matching
// bitmap while retaining the existing font and layout for ASCII.
template<class T> void drawGerman(T& target,const String& text,int x,int y,uint16_t fg,uint16_t bg){
  const char* p=text.c_str();
  while(*p){
    uint8_t c=uint8_t(*p++);
    if(c==0xC3 && *p){
      uint8_t d=uint8_t(*p++);
      // Complete glyphs, 8 pixels wide, 16 pixels high.
      // The two dots occupy columns 1-2 and 5-6, with a clear gap.
      static const uint8_t glyphs[][16]={
        {0,0,0x66,0x66,0,0,0x3C,0x42,0x02,0x3E,0x42,0x42,0x3E,0,0,0}, // ä
        {0,0,0x66,0x66,0,0,0x3C,0x42,0x42,0x42,0x42,0x42,0x3C,0,0,0}, // ö
        {0,0,0x66,0x66,0,0,0x42,0x42,0x42,0x42,0x42,0x42,0x3E,0,0,0}, // ü
        {0x66,0x66,0,0x18,0x24,0x42,0x42,0x42,0x7E,0x42,0x42,0x42,0x42,0,0,0}, // Ä
        {0x66,0x66,0,0x3C,0x42,0x42,0x42,0x42,0x42,0x42,0x42,0x42,0x3C,0,0,0}, // Ö
        {0x66,0x66,0,0x42,0x42,0x42,0x42,0x42,0x42,0x42,0x42,0x42,0x3C,0,0,0}, // Ü
        {0,0,0,0x38,0x44,0x44,0x48,0x50,0x48,0x44,0x44,0x44,0x58,0x40,0x40,0} // ß
      };
      int idx=-1;
      switch(d){
        case 0xA4:idx=0;break;case 0xB6:idx=1;break;case 0xBC:idx=2;break;
        case 0x84:idx=3;break;case 0x96:idx=4;break;case 0x9C:idx=5;break;
        case 0x9F:idx=6;break;
      }
      if(idx>=0){
        target.fillRect(x,y,9,16,bg);
        for(int j=0;j<16;j++)for(int k=0;k<8;k++)
          if(glyphs[idx][j]&(0x80>>k))target.drawPixel(x+k,y+j,fg);
        x+=9;continue;
      }
      c='?';
    }
    char ch[2]={char(c),0};
    x+=target.drawString(ch,x,y,2);
  }
}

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
      const char* labels[3]={Scanner::state().running?"Scan stoppen":"Scan starten","Peak zurücksetzen","Zurück"};
      for(int i=0;i<3;i++){
        int y=192+i*29;
        uint16_t bg=scannerRow==i?TFT_DARKGREEN:0x18E3;
        tft.fillRoundRect(4,y,158,26,4,bg);
        tft.setTextColor(TFT_WHITE,bg);
        drawGerman(tft,labels[i],8,y+5,TFT_WHITE,bg);
      }
    } else if(page==3) {
      updateSpectrum(scannerRow);
    } else if(page==5) {
      tft.drawString(WebAdmin::isSetup()?"Setup: offener AP":"WLAN Client",8,84,2);
      tft.drawString(WebAdmin::network(),8,106,2);
      tft.drawString(WebAdmin::isSetup()?"Ohne WLAN-Passwort":"WebIF ohne Login",8,130,2);
      tft.drawString(WebAdmin::address(),8,178,2);
      tft.drawString(WebAdmin::isSetup()?"Browser: Setup":"Browser: WebIF",8,202,2);
    } else if(page==6) {
      tft.drawString("Encoder RGB",8,84,2);
      String labels[3]={String("Farbe: ")+EncoderLED::name(),String("Helligkeit: ")+EncoderLED::brightness()+"%","Zurück"};
      for(int i=0;i<3;i++){
        int y=110+i*34;
        uint16_t bg=settingsRow==i?(editing?TFT_BLUE:TFT_DARKGREEN):0x18E3;
        tft.fillRoundRect(4,y,158,30,4,bg);
        tft.setTextColor(TFT_WHITE,bg);
        drawGerman(tft,labels[i],8,y+7,TFT_WHITE,bg);
      }
      tft.drawRect(8,220,154,12,TFT_LIGHTGREY);
      tft.fillRect(10,222,150*EncoderLED::brightness()/100,8,TFT_GREEN);
      tft.setTextColor(TFT_LIGHTGREY,TFT_BLACK);
      drawGerman(tft,editing?"Drehen: Ändern":"Drehen: Auswahl",8,250,TFT_LIGHTGREY,TFT_BLACK);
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
    drawGerman(tft,page==6?(editing?"Druck: Speichern":"Druck: OK"):((page==1||page==3)?"Druck: OK":"Druck: Zurück"),8,284,TFT_GREEN,TFT_BLACK);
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
void updateSpectrum(int row){
  const auto& s=Scanner::state();
  digitalWrite(RF_CS,HIGH);digitalWrite(SD_CS,HIGH);
  if(!spectrum.created()){
    spectrum.setColorDepth(16);
    if(!spectrum.createSprite(170,220)){
      tft.setTextColor(TFT_RED,TFT_BLACK);
      tft.drawString("Speicherfehler",8,100,2);
      tft.drawString("Druck: Auswahl",8,250,2);
      return;
    }
  }
  spectrum.fillSprite(TFT_BLACK);
  spectrum.setTextColor(TFT_LIGHTGREY,TFT_BLACK);
  spectrum.drawString(s.error?String("RF Fehler: ")+s.error:(s.running?"RX aktiv":"Scan gestoppt"),4,0,2);
  constexpr int x0=29,x1=164,y0=20,y1=116;
  for(int db=-120;db<=-20;db+=20){
    int y=y1-(db+120)*(y1-y0)/100;
    spectrum.drawFastHLine(x0,y,x1-x0+1,TFT_DARKGREY);
    spectrum.drawString(String(db),2,y-3,1);
  }
  for(int i=0;i<=4;i++)spectrum.drawFastVLine(x0+(x1-x0)*i/4,y0,y1-y0+1,TFT_DARKGREY);
  auto plot=[&](bool peak,uint16_t color){
    bool prev=false;int px=0,py=0;
    for(unsigned i=0;i<Scanner::Count;i++){
      float r;
      bool ok=peak?Scanner::peakSample(i,r):Scanner::sample(i,r);
      if(!ok){prev=false;continue;}
      uint32_t f=Scanner::StartHz+i*Scanner::StepHz;
      if(f>Scanner::EndHz)f=Scanner::EndHz;
      int x=x0+(uint64_t)(f-Scanner::StartHz)*(x1-x0)/(Scanner::EndHz-Scanner::StartHz);
      int y=y1-(int)((constrain(r,-120.0f,-20.0f)+120.0f)*(y1-y0)/100.0f);
      if(prev)spectrum.drawLine(px,py,x,y,color);else spectrum.drawPixel(x,y,color);
      prev=true;px=x;py=y;
    }
  };
  plot(true,TFT_YELLOW);plot(false,TFT_GREEN);
  spectrum.drawString("433.05",18,120,1);
  spectrum.drawString("433.92",78,120,1);
  spectrum.drawString("434.79",130,120,1);
  spectrum.setTextColor(TFT_GREEN,TFT_BLACK);spectrum.drawString("Live",4,132,1);
  spectrum.setTextColor(TFT_YELLOW,TFT_BLACK);spectrum.drawString("Max-Hold",49,132,1);
  spectrum.setTextColor(TFT_WHITE,TFT_BLACK);
  spectrum.drawString(s.peakValid?String(s.peakFrequency/1000000.0,3)+" MHz "+String(s.peak,0)+"dBm":"Peak: ---",4,145,2);
  const char* labels[3]={s.running?"Scan stoppen":"Scan starten","Peak Reset","Zurück"};
  for(int i=0;i<3;i++){
    int y=164+i*18;
    uint16_t bg=row==i?TFT_DARKGREEN:0x18E3;
    spectrum.fillRoundRect(4,y,158,17,3,bg);
    spectrum.setTextColor(TFT_WHITE,bg);
    drawGerman(spectrum,labels[i],8,y+1,TFT_WHITE,bg);
  }
  spectrum.pushSprite(0,79);
}

}
