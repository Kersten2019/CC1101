#include "display.h"
#include "sync.h"
#include "scanner.h"
#include "sniffer.h"
#include "rf_settings.h"
#include "encoder_led.h"
#include "board_pins.h"
#include "web_admin.h"
#include "signal_catalog.h"
#include "signal_catalog_nav.h"
#include "tx_timing_test.h"
#include <TFT_eSPI.h>
#include <U8g2_for_TFT_eSPI.h>
#include <LittleFS.h>
#include <cstring>
#include <esp_heap_caps.h>

namespace Display {
namespace {
TFT_eSPI tft;
TFT_eSprite spectrum(&tft);
TFT_eSprite scannerPanel(&tft);
// Compare native RGB565 sprite pixels, transfer changed 8-row strips only.
uint16_t* previous=nullptr;
int previousY=-1,previousH=0;
void invalidatePanel(){previousY=-1;}
void pushChanged(TFT_eSprite& sprite,int y,int h){
  constexpr int width=170, rows=8;
  if(!previous)previous=(uint16_t*)heap_caps_malloc(width*216*sizeof(uint16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  auto* pixels=(uint16_t*)sprite.getPointer();
  bool full=!previous||previousY!=y||previousH!=h;
  for(int row=0;row<h;row+=rows){
    int n=min(rows,h-row);
    size_t bytes=width*n*sizeof(uint16_t);
    auto* src=pixels+row*width;
    if(!full&&!memcmp(previous+row*width,src,bytes))continue;
    {
      Sync::Guard spiLock(Sync::spi);
      digitalWrite(RF_CS,HIGH);digitalWrite(SD_CS,HIGH);
      sprite.pushSprite(0,y+row,0,row,width,n);
    }
    if(previous)memcpy(previous+row*width,src,bytes);
    // Allow RF worker to run between physical transfers.
    if(!full && Scanner::state().running)delay(1);
  }
  previousY=y;previousH=h;
}
constexpr int MENU_COUNT=MenuCount, VISIBLE_ROWS=VisibleRows;

// One real Latin-1 font for all normal UI text, on TFT and sprite.
U8g2_for_TFT_eSPI uiFont;
void drawUI(TFT_eSPI& target,const String& text,int x,int y,uint16_t fg,uint16_t bg){
  uiFont.begin(target);
  uiFont.setFont(u8g2_font_helvR10_tf);
  uiFont.setFontMode(1);
  uiFont.setForegroundColor(fg);
  uiFont.setBackgroundColor(bg);
  uiFont.drawUTF8(x,y+12,text.c_str());
}

String shortName(const char* value){
  // Do not truncate in the middle of a UTF-8 code point.
  size_t i=0,chars=0;
  while(value[i]&&chars<15){++i;while(value[i]&&(uint8_t(value[i])&0xc0)==0x80)++i;++chars;}
  String result(value);
  if(value[i])result=result.substring(0,i)+"...";
  return result;
}

const char* menuItems[MENU_COUNT]={"Fernbedienungen","Scanner","Sniffer","Spektrum","Dateien","WLAN / OTA","Einstellungen","Systemstatus","HF-Diagnose"};

}
void begin(){
  pinMode(LCD_BL,OUTPUT);
  digitalWrite(LCD_BL,HIGH);
  tft.init();
  tft.setRotation(DISPLAY_ROTATION);
}
void render(const char* version,int page,int selected,int firstVisible,bool fsOK,int radioStatus,int settingsRow,bool editing,int scannerRow,int profileDraft,int remoteAction,int remoteTestResult) {
  Sync::Guard stateLock(Sync::scan);
  Sync::Guard spiLock(Sync::spi);
  digitalWrite(RF_CS,HIGH);
  digitalWrite(SD_CS,HIGH);
  invalidatePanel();
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_GREEN,TFT_BLACK);
  drawUI(tft,"T-Embedded CC1101",8,8,TFT_GREEN,TFT_BLACK);
  drawUI(tft,version,8,28,TFT_GREEN,TFT_BLACK);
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
      drawUI(tft,menuItems[index],10,y+7,active?TFT_WHITE:TFT_LIGHTGREY,active?TFT_DARKGREEN:0x18E3);
    }
    tft.setTextColor(TFT_LIGHTGREY,TFT_BLACK);
    drawUI(tft,String(selected+1)+"/"+String(MENU_COUNT)+"  Druck: OK",8,266,TFT_LIGHTGREY,TFT_BLACK);
    drawUI(tft,"Drehen: Auswahl",8,284,TFT_LIGHTGREY,TFT_BLACK);
  } else {
    drawUI(tft,page==RFPage?"Funkempfang (RF)":page==EncoderPage?"Encoder RGB":page==SnifferConfigPage?"Sniffer-Konfiguration":page==RemoteDetailPage?"Signaldetails":page==DiagnosticsPage?"HF-Diagnose":menuItems[page],8,60,TFT_LIGHTGREY,TFT_BLACK);
    if(page==0) {
      const int count=SignalCatalog::count();
      drawUI(tft,SignalCatalog::available()?String(count)+" gespeicherte Signale":"Speicher nicht bereit",8,80,TFT_LIGHTGREY,TFT_BLACK);
      const int first=SignalCatalogNav::firstVisible(settingsRow,count);
      for(int row=0;row<SignalCatalogNav::VisibleRows;row++){
        const int index=first+row;if(index>count)break;
        const int y=100+row*32;const bool active=index==settingsRow;
        const uint16_t bg=active?TFT_DARKGREEN:0x18E3;
        const auto* entry=SignalCatalog::entry(index);
        tft.fillRoundRect(4,y,158,29,4,bg);
        drawUI(tft,entry?shortName(entry->name):String("Zurück"),10,y+7,active?TFT_WHITE:TFT_LIGHTGREY,bg);
      }
      if(SignalCatalog::omitted()||SignalCatalog::invalid())
        drawUI(tft,String("Limit: ")+String(SignalCatalog::omitted())+" / Fehler: "+String(SignalCatalog::invalid()),8,264,TFT_YELLOW,TFT_BLACK);
      else if(count==0&&SignalCatalog::available())
        drawUI(tft,"Keine RFS-Dateien",8,150,TFT_LIGHTGREY,TFT_BLACK);
    } else if(page==RemoteDetailPage){
      const auto* entry=SignalCatalog::entry(settingsRow);
      if(entry){
        drawUI(tft,shortName(entry->name),8,82,TFT_WHITE,TFT_BLACK);
        drawUI(tft,String(entry->frequencyHz/1000000.0,3)+" MHz / "+(entry->ook?"OOK":"FSK"),8,100,TFT_WHITE,TFT_BLACK);
        drawUI(tft,String("RFS v")+String(entry->version)+(entry->hasRaw?" / RAW":" / ohne RAW"),8,118,TFT_WHITE,TFT_BLACK);
        drawUI(tft,String("Pulse: ")+String(entry->observedPulses),8,136,TFT_WHITE,TFT_BLACK);
        drawUI(tft,String("CRC OK | Gruppen: ")+String(entry->groupCount),8,154,TFT_GREEN,TFT_BLACK);
        drawUI(tft,String("Begrenzt: ")+String(entry->boundedCount)+"/"+String(entry->observationCount),8,172,TFT_WHITE,TFT_BLACK);
        drawUI(tft,String("Symbol: ")+String(entry->bitTenths/10.0,1)+" us",8,190,TFT_WHITE,TFT_BLACK);
        SignalCatalog::Group g;
        if(SignalCatalog::group(settingsRow,remoteAction,g)){
          drawUI(tft,String("Gruppe ")+String(remoteAction+1)+"/"+String(entry->groupCount)+": "+String(g.bits)+" Bit",8,210,TFT_WHITE,TFT_BLACK);
          drawUI(tft,String("Begrenzt: ")+String(g.boundedCount)+"/"+String(g.count),8,230,TFT_LIGHTGREY,TFT_BLACK);
          drawUI(tft,String("Präambel: ")+String(g.preambleBits)+" Bit",8,250,TFT_LIGHTGREY,TFT_BLACK);
        }else drawUI(tft,entry->groupCount?"Analyse nicht im RAM":"Keine Analysegruppen",8,210,TFT_LIGHTGREY,TFT_BLACK);
        drawUI(tft,"HEX/BIN im WebIF",8,268,TFT_LIGHTGREY,TFT_BLACK);
      }else drawUI(tft,"Nicht verfügbar",8,84,TFT_YELLOW,TFT_BLACK);
    } else if(page==DiagnosticsPage){
      drawUI(tft,"433,920 MHz / OOK",8,84,TFT_WHITE,TFT_BLACK);
      drawUI(tft,String("400 us / ")+String(int(TxTimingTest::PowerDbm))+" dBm",8,106,TFT_WHITE,TFT_BLACK);
      drawUI(tft,"Feste Testsignale",8,128,TFT_LIGHTGREY,TFT_BLACK);
      const char* labels[]={"HF-Timingtest","Referenztest","Zurück"};
      for(int i=0;i<3;i++){
        int y=150+32*i;uint16_t bg=remoteAction==i?TFT_DARKGREEN:0x18E3;
        tft.fillRoundRect(4,y,158,29,4,bg);drawUI(tft,labels[i],8,y+7,TFT_WHITE,bg);
      }
      if(remoteTestResult!=TxTimingTest::NoResult)
        drawUI(tft,remoteTestResult==0?String("Test OK"):String("Fehler: ")+String(remoteTestResult),8,254,remoteTestResult==0?TFT_GREEN:TFT_RED,TFT_BLACK);
    } else if(page==1) {
      updateScanner();
      String labels[4]={Scanner::state().running?"Scan stoppen":"Scan starten","Peak zurücksetzen",String("Profil: ")+(profileDraft>=0?Scanner::profileName(profileDraft):Scanner::profile().name),"Zurück"};
      for(int i=0;i<4;i++){
        int y=188+i*23;
        uint16_t bg=scannerRow==i?(i==2&&profileDraft>=0?TFT_BLUE:TFT_DARKGREEN):0x18E3;
        tft.fillRoundRect(4,y,158,22,4,bg);
        tft.setTextColor(TFT_WHITE,bg);
        drawUI(tft,labels[i],8,y+5,TFT_WHITE,bg);
      }
    } else if(page==2) {
      const auto raw=Sniffer::state();
      drawUI(tft,String(RFSettings::fixedHz()/1000000.0,3)+" MHz",8,82,TFT_WHITE,TFT_BLACK);
      if(raw.running){
        drawUI(tft,raw.rmt?"RMT RX aktiv":"GPIO RX aktiv",8,120,TFT_GREEN,TFT_BLACK);
        drawUI(tft,"Aufnahme läuft",8,150,TFT_WHITE,TFT_BLACK);
        drawUI(tft,"Live-Daten im WebIF",8,176,TFT_LIGHTGREY,TFT_BLACK);
        tft.fillRoundRect(4,228,158,30,4,TFT_DARKGREEN);
        drawUI(tft,"RAW stoppen",8,236,TFT_WHITE,TFT_DARKGREEN);
      }else{
      drawUI(tft,raw.error?String("RF Fehler: ")+raw.error:(raw.running?(raw.rmt?"RMT RX aktiv":"GPIO RX aktiv"):(raw.count==Sniffer::Capacity?"Puffer voll - Stopp":"RAW gestoppt")),8,102,raw.error?TFT_RED:(raw.count==Sniffer::Capacity?TFT_YELLOW:TFT_GREEN),TFT_BLACK);
      drawUI(tft,"Pulse: "+String(raw.count),8,124,TFT_WHITE,TFT_BLACK);
      drawUI(tft,raw.count?String("Zeit: ")+String(raw.wallUs/1000000.0,2)+" s":String("Methode: ")+(raw.rmt?"RMT":"GPIO"),8,144,TFT_WHITE,TFT_BLACK);
      drawUI(tft,"Puffer: "+String((uint64_t)raw.count*100/Sniffer::Capacity)+"%",8,164,TFT_WHITE,TFT_BLACK);
      drawUI(tft,"Flankenfehler: "+String(raw.edgeErrors),8,184,raw.edgeErrors?TFT_YELLOW:TFT_WHITE,TFT_BLACK);
      const char* labels[]={raw.running?"RAW stoppen":"RAW starten","Konfiguration","Zurück"};
      for(int i=0;i<3;i++){
        int y=202+i*26;uint16_t bg=scannerRow==i?TFT_DARKGREEN:0x18E3;
        tft.fillRoundRect(4,y,158,24,4,bg);drawUI(tft,labels[i],8,y+4,TFT_WHITE,bg);
      }
      }
    } else if(page==SnifferConfigPage){
      const char* labels[]={"Empfangsmethode","Kurzpulsfilter","Blockpause","Teststandard laden","Zurück"};
      String values[]={Sniffer::state().rmt?"RMT":"GPIO",RFSettings::rmtFilterUs()?String(RFSettings::rmtFilterUs())+" us":String("Aus"),String(RFSettings::rmtIdleUs()/1000)+" ms","",""};
      for(int i=0;i<5;i++){
        int y=80+i*39;uint16_t bg=settingsRow==i?(editing?TFT_BLUE:TFT_DARKGREEN):0x18E3;
        tft.fillRoundRect(4,y,158,36,4,bg);
        drawUI(tft,labels[i],8,y+(i<3?1:10),TFT_LIGHTGREY,bg);
        if(i<3)drawUI(tft,values[i],8,y+18,TFT_WHITE,bg);
      }
    } else if(page==3) {
      updateSpectrum(scannerRow,profileDraft);
    } else if(page==5) {
      drawUI(tft,WebAdmin::isSetup()?"Setup: offener AP":"WLAN Client",8,84,TFT_WHITE,TFT_BLACK);
      drawUI(tft,WebAdmin::network(),8,106,TFT_WHITE,TFT_BLACK);
      drawUI(tft,WebAdmin::isSetup()?"Ohne WLAN-Passwort":"WebIF ohne Login",8,130,TFT_WHITE,TFT_BLACK);
      drawUI(tft,WebAdmin::address(),8,178,TFT_WHITE,TFT_BLACK);
      drawUI(tft,WebAdmin::isSetup()?"Browser: Setup":"Browser: WebIF",8,202,TFT_WHITE,TFT_BLACK);
    } else if(page==6) {
      const char* labels[]={"Encoder RGB","Funkempfang (RF)","Zurück"};
      for(int i=0;i<3;i++){
        int y=90+i*39;
        uint16_t bg=settingsRow==i?TFT_DARKGREEN:0x18E3;
        tft.fillRoundRect(4,y,158,35,4,bg);
        drawUI(tft,labels[i],8,y+10,TFT_WHITE,bg);
      }
    } else if(page==EncoderPage) {
      String labels[3]={String("Farbe: ")+EncoderLED::name(),String("Helligkeit: ")+EncoderLED::brightness()+"%","Zurück"};
      for(int i=0;i<3;i++){
        int y=110+i*34;
        uint16_t bg=settingsRow==i?(editing?TFT_BLUE:TFT_DARKGREEN):0x18E3;
        tft.fillRoundRect(4,y,158,30,4,bg);
        tft.setTextColor(TFT_WHITE,bg);
        drawUI(tft,labels[i],8,y+7,TFT_WHITE,bg);
      }
      tft.drawRect(8,220,154,12,TFT_LIGHTGREY);
      tft.fillRect(10,222,150*EncoderLED::brightness()/100,8,TFT_GREEN);
      tft.setTextColor(TFT_LIGHTGREY,TFT_BLACK);
      drawUI(tft,editing?"Drehen: Ändern":"Drehen: Auswahl",8,250,TFT_LIGHTGREY,TFT_BLACK);
    } else if(page==RFPage) {
      int first=constrain(settingsRow-4,0,RFSettings::Rows-5);
      for(int i=0;i<5;i++){
        int n=first+i,y=80+i*39;
        uint16_t bg=settingsRow==n?(editing?TFT_BLUE:TFT_DARKGREEN):0x18E3;
        tft.fillRoundRect(4,y,158,37,4,bg);
        drawUI(tft,RFSettings::label(n),8,y+1,TFT_LIGHTGREY,bg);
        drawUI(tft,RFSettings::value(n),8,y+18,TFT_WHITE,bg);
      }
    } else if(page==7) {
      drawUI(tft,"433.920 MHz",8,90,TFT_LIGHTGREY,TFT_BLACK);
      drawUI(tft,radioStatus==0?"CC1101: OK":"CC1101: FEHLER",8,114,TFT_LIGHTGREY,TFT_BLACK);
      drawUI(tft,"LittleFS: "+String(fsOK?"OK":"FEHLER"),8,138,TFT_LIGHTGREY,TFT_BLACK);
      drawUI(tft,"WLAN: "+String(WebAdmin::isSetup()?"Setup":(WebAdmin::connected()?"Client":"Offline")),8,162,TFT_LIGHTGREY,TFT_BLACK);
      const char* actions[2]={"Zurück","ESP neu starten"};
      for(int i=0;i<2;i++){
        int y=202+i*30;
        uint16_t bg=settingsRow==i?TFT_DARKGREEN:0x18E3;
        tft.fillRoundRect(4,y,158,26,4,bg);
        drawUI(tft,actions[i],8,y+5,TFT_WHITE,bg);
      }
    } else if(page==4) {
      drawUI(tft,fsOK?"LittleFS: OK":"LittleFS: FEHLER",8,90,TFT_LIGHTGREY,TFT_BLACK);
      if(fsOK) {
        drawUI(tft,"Belegt: "+String(LittleFS.usedBytes()/1024)+" KiB",8,114,TFT_LIGHTGREY,TFT_BLACK);
        drawUI(tft,"Gesamt: "+String(LittleFS.totalBytes()/1024)+" KiB",8,138,TFT_LIGHTGREY,TFT_BLACK);
      }
      drawUI(tft,"Verwaltung im WebIF",8,174,TFT_LIGHTGREY,TFT_BLACK);
    } else {
      drawUI(tft,"In Entwicklung",8,100,TFT_LIGHTGREY,TFT_BLACK);
      drawUI(tft,"Noch nicht aktiv",8,126,TFT_LIGHTGREY,TFT_BLACK);
    }
    tft.setTextColor(TFT_GREEN,TFT_BLACK);
    drawUI(tft,(page==EncoderPage||page==RFPage||page==SnifferConfigPage)?(editing?"Druck: Speichern":"Druck: OK"):((page==1||page==3)&&profileDraft>=0?"Druck: Speichern":((page==0||page==DiagnosticsPage||page==1||page==2||page==3||page==6||page==7)?"Druck: OK":"Druck: Zurück")),8,284,TFT_GREEN,TFT_BLACK);
  }
  tft.setTextColor(TFT_GREEN,TFT_BLACK);
  drawUI(tft,Sniffer::state().running?"RF RX RAW":(Scanner::state().running?"RF RX SCAN":"RF STANDBY"),8,302,TFT_GREEN,TFT_BLACK);
}
void updateScanner(){
  const auto s=Scanner::state();
  const auto p=Scanner::profile();
  if(!scannerPanel.created()){
    scannerPanel.setColorDepth(16);
    if(!scannerPanel.createSprite(170,108))return;
  }
  scannerPanel.fillSprite(TFT_BLACK);
  scannerPanel.setTextColor(TFT_LIGHTGREY,TFT_BLACK);
  drawUI(scannerPanel,String(p.startHz/1000000.0,3)+(p.count==1?" MHz":" - "+String(p.endHz/1000000.0,3)+" MHz"),8,0,TFT_LIGHTGREY,TFT_BLACK);
  scannerPanel.setTextColor(s.error?TFT_RED:TFT_GREEN,TFT_BLACK);
  drawUI(scannerPanel,s.error?String("RF Fehler: ")+s.error:(s.running?(p.count==1?String("RX Signale: ")+s.events:String("Scan aktiv")):String("Scan gestoppt")),8,18,s.error?TFT_RED:TFT_GREEN,TFT_BLACK);
  scannerPanel.setTextColor(TFT_WHITE,TFT_BLACK);
  drawUI(scannerPanel,s.valid?String(s.frequency/1000000.0,3)+" MHz":"--- MHz",8,36,TFT_WHITE,TFT_BLACK);
  drawUI(scannerPanel,s.valid?String(s.rssi,0)+" dBm "+String(s.rate)+"/s":"--- dBm",8,54,TFT_WHITE,TFT_BLACK);
  scannerPanel.setTextColor(TFT_GREEN,TFT_BLACK);
  drawUI(scannerPanel,s.peakValid?String("Peak: ")+String(s.peak,1)+" dBm":"Peak: ---",8,72,TFT_GREEN,TFT_BLACK);
  drawUI(scannerPanel,s.peakValid?String(s.peakFrequency/1000000.0,3)+" MHz":"--- MHz",8,90,TFT_GREEN,TFT_BLACK);
  pushChanged(scannerPanel,80,108);
}
void updateSpectrum(int row,int profileDraft){
  Scanner::State s;
  Scanner::Profile p;
  float live[Scanner::Count], peaks[Scanner::Count];
  bool liveOK[Scanner::Count], peakOK[Scanner::Count];
  {
    Sync::Guard stateLock(Sync::scan);
    s=Scanner::state();p=Scanner::profile();
    for(unsigned i=0;i<p.count;i++){
      liveOK[i]=Scanner::sample(i,live[i]);
      peakOK[i]=Scanner::peakSample(i,peaks[i]);
    }
  }
  if(!spectrum.created()){
    spectrum.setColorDepth(16);
    if(!spectrum.createSprite(170,204)){
      Sync::Guard spiLock(Sync::spi);
      tft.setTextColor(TFT_RED,TFT_BLACK);
      drawUI(tft,"Speicherfehler",8,100,TFT_RED,TFT_BLACK);
      drawUI(tft,"Druck: Auswahl",8,250,TFT_RED,TFT_BLACK);
      return;
    }
  }
  spectrum.fillSprite(TFT_BLACK);
  spectrum.setTextColor(TFT_LIGHTGREY,TFT_BLACK);
  drawUI(spectrum,s.error?String("RF Fehler: ")+s.error:(s.running?String(s.rate)+"/s  "+(p.count==1?String("RX: ")+s.events:String("Scan")):String("Scan gestoppt")),4,0,TFT_LIGHTGREY,TFT_BLACK);
  constexpr int x0=29,x1=164,y0=20,y1=86;
  for(int db=-120;db<=-20;db+=20){
    int y=y1-(db+120)*(y1-y0)/100;
    spectrum.drawFastHLine(x0,y,x1-x0+1,TFT_DARKGREY);
    spectrum.drawString(String(db),2,y-3,1);
  }
  for(int i=0;i<=4;i++)spectrum.drawFastVLine(x0+(x1-x0)*i/4,y0,y1-y0+1,TFT_DARKGREY);
  auto plot=[&](bool peak,uint16_t color){
    bool prev=false;int px=0,py=0;
    for(unsigned i=0;i<p.count;i++){
      bool ok=peak?peakOK[i]:liveOK[i];
      if(!ok){prev=false;continue;}
      float r=peak?peaks[i]:live[i];
      uint32_t f=p.startHz+i*Scanner::StepHz;if(f>p.endHz)f=p.endHz;
      int x=p.count==1?(x0+x1)/2:x0+(uint64_t)(f-p.startHz)*(x1-x0)/(p.endHz-p.startHz);
      int y=y1-(int)((constrain(r,-120.0f,-20.0f)+120.0f)*(y1-y0)/100.0f);
      if(p.count==1){if(peak)spectrum.drawFastHLine(x-12,y,25,color);else spectrum.fillRect(x-4,y,9,y1-y+1,color);}
      else if(prev)spectrum.drawLine(px,py,x,y,color);else spectrum.drawPixel(x,y,color);
      prev=true;px=x;py=y;
    }
  };
  plot(true,TFT_YELLOW);plot(false,TFT_GREEN);
  if(p.count==1)spectrum.drawString(String(p.startHz/1000000.0,3)+" MHz",62,90,1);
  else{
    spectrum.drawString(String(p.startHz/1000000.0,3),12,90,1);
    spectrum.drawString(String((p.startHz+p.endHz)/2000000.0,3),76,90,1);
    spectrum.drawString(String(p.endHz/1000000.0,3),126,90,1);
  }
  spectrum.setTextColor(TFT_GREEN,TFT_BLACK);spectrum.drawString("Live",4,102,1);
  spectrum.setTextColor(TFT_YELLOW,TFT_BLACK);spectrum.drawString("Max-Hold",49,102,1);
  spectrum.setTextColor(TFT_WHITE,TFT_BLACK);
  drawUI(spectrum,s.peakValid?String(s.peakFrequency/1000000.0,3)+" MHz "+String(s.peak,0)+"dBm":"Peak: ---",4,114,TFT_WHITE,TFT_BLACK);
  String labels[4]={s.running?"Scan stoppen":"Scan starten","Peak Reset",String("Profil: ")+(profileDraft>=0?Scanner::profileName(profileDraft):p.name),"Zurück"};
  for(int i=0;i<4;i++){
    int y=132+i*18;
    uint16_t bg=row==i?(i==2&&profileDraft>=0?TFT_BLUE:TFT_DARKGREEN):0x18E3;
    spectrum.fillRoundRect(4,y,158,17,3,bg);
    spectrum.setTextColor(TFT_WHITE,bg);
    drawUI(spectrum,labels[i],8,y+1,TFT_WHITE,bg);
  }
  // End at y=282; reserve y=284 onward for the fixed footer.
  pushChanged(spectrum,79,204);
}

}
