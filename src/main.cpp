#include <Arduino.h>
#include <RotaryEncoder.h>
#include <LittleFS.h>
#include "board_pins.h"
#include "web_admin.h"
#include "build_info.h"
#include "logger.h"
#include "sync.h"
#include "display.h"
#include "radio.h"
#include "rf_settings.h"
#include "scanner.h"
#include "sniffer.h"
#include "encoder_led.h"
#include "signal_catalog.h"
#include "signal_catalog_nav.h"
#include "tx_timing_test.h"

constexpr char VERSION[] = "0.6.0-alpha.8";
RotaryEncoder encoder(ENC_A, ENC_B, RotaryEncoder::LatchMode::TWO03);
bool fsOK=false;
int radioStatus=-1, page=-1, selected=0, firstVisible=0;
int settingsRow=0, scannerRow=0;
int remoteAction=2, remoteTestResult=TxTimingTest::NoResult;
bool settingsEditing=false;
int profileDraft=-1;
bool rawKey=HIGH, stableKey=HIGH;
unsigned long keyChanged=0;
long lastPosition=0;
void render(){
  static bool rawPainted=false;
  const bool active=page==2 && Sniffer::state().running;
  if(active && rawPainted)return;
  rawPainted=active;
  Display::render(VERSION,page,selected,firstVisible,fsOK,radioStatus,settingsRow,settingsEditing,scannerRow,profileDraft,remoteAction,remoteTestResult);
}

void setup() {
  pinMode(POWER_EN,OUTPUT);digitalWrite(POWER_EN,HIGH);
  for(int p:{LCD_CS,SD_CS,RF_CS}){pinMode(p,OUTPUT);digitalWrite(p,HIGH);}
  Serial.begin(115200);delay(100);
  if(!Sync::begin()){Serial.println("Mutex initialization failed");while(true)delay(1000);}
  Serial.print(BuildInfo::report(VERSION));
  Logger::write("INFO",String("Firmware ")+VERSION+" gestartet");
  pinMode(ENC_KEY,INPUT_PULLUP);pinMode(USER_KEY,INPUT_PULLUP);
  Display::begin();
  EncoderLED::begin();
  RFSettings::begin();
  radioStatus=Radio::begin();
  Scanner::begin();
  // Never format automatically; preserve existing recordings on mount failure.
  fsOK=LittleFS.begin(false,"/littlefs",10,"littlefs");
  if(fsOK)LittleFS.mkdir("/signals");
  Logger::write(fsOK?"INFO":"ERROR",fsOK?"LittleFS eingebunden":"LittleFS mount fehlgeschlagen");
  SignalCatalog::refreshIfDirty(fsOK);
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
      selected=constrain(selected+(int)delta,0,Display::MenuCount-1);
      if(selected<firstVisible)firstVisible=selected;
      if(selected>=firstVisible+Display::VisibleRows)firstVisible=selected-Display::VisibleRows+1;
      render();
    }else if(page==0){
      settingsRow=SignalCatalogNav::move(settingsRow,delta,SignalCatalog::count());
      render();
    }else if(page==Display::RemoteDetailPage){
      const auto* e=SignalCatalog::entry(settingsRow);
      const int last=e&&e->summaryCached&&e->groupCount?int(e->groupCount)-1:0;
      remoteAction=constrain(remoteAction+(int)delta,0,last);render();
    }else if(page==Display::DiagnosticsPage){
      remoteAction=constrain(remoteAction+(int)delta,0,2);render();
    }else if((page==1||page==3)){
      if(profileDraft>=0)profileDraft=((profileDraft-(int)delta)%4+4)%4;
      else scannerRow=constrain(scannerRow+(int)delta,0,3);
      render();
    }else if(page==2){
      if(!Sniffer::state().running){scannerRow=constrain(scannerRow+(int)delta,0,2);render();}
    }else if(page==Display::SnifferConfigPage){
      if(settingsEditing)RFSettings::changeRmt(settingsRow,(int)delta);
      else settingsRow=constrain(settingsRow+(int)delta,0,4);
      render();
    }else if(page==Display::RFPage){
      if(settingsEditing)RFSettings::change(settingsRow,(int)delta);
      else settingsRow=constrain(settingsRow+(int)delta,0,RFSettings::Rows-1);
      render();
    }else if(page==7){
      settingsRow=constrain(settingsRow+(int)delta,0,1);
      render();
    }else if(page==6){
      settingsRow=constrain(settingsRow+(int)delta,0,2);
      render();
    }else if(page==Display::EncoderPage){
      if(settingsEditing){
        if(settingsRow==0)EncoderLED::changeMode(-(int)delta);
        else if(settingsRow==1)EncoderLED::changeBrightness(-(int)delta);
      }else settingsRow=constrain(settingsRow+(int)delta,0,2);
      render();
    }
  }
  bool key=digitalRead(ENC_KEY);
  if(key!=rawKey){rawKey=key;keyChanged=millis();}
  if(rawKey!=stableKey && millis()-keyChanged>=35) {
    stableKey=rawKey;
    if(stableKey==LOW) {
      if(page==0){
        page=settingsRow<SignalCatalog::count()?Display::RemoteDetailPage:-1;
        remoteAction=0;
      }else if(page==Display::RemoteDetailPage){
        page=0;
      }else if(page==Display::DiagnosticsPage){
        if(remoteAction==2)page=-1;
        else if(Sniffer::state().running||Scanner::state().running)remoteTestResult=ESP_ERR_INVALID_STATE;
        else if(remoteAction==1)remoteTestResult=Radio::testReference();
        else remoteTestResult=Radio::testTiming(4000);
      }
      }else if((page==1||page==3)){
        if(scannerRow==0){if(Scanner::state().running)Scanner::stop();else Scanner::start();}
        else if(scannerRow==1)Scanner::resetPeak();
        else if(scannerRow==2){
          if(profileDraft<0)profileDraft=Scanner::selectedProfile();
          else {Scanner::selectProfile(profileDraft);profileDraft=-1;}
        }
        else {Scanner::stop();profileDraft=-1;page=-1;}
      }else if(page==2){
        if(Sniffer::state().running){Sniffer::stop();scannerRow=0;}
        else if(scannerRow==0)Sniffer::start();
        else if(scannerRow==1){page=Display::SnifferConfigPage;settingsRow=0;settingsEditing=false;}
        else page=-1;
      }else if(page==Display::SnifferConfigPage){
        if(settingsEditing){settingsEditing=false;RFSettings::saveRmt();}
        else if(settingsRow==0)Sniffer::toggleBackend();
        else if(settingsRow==3){RFSettings::resetRmt();RFSettings::saveRmt();}
        else if(settingsRow==4){page=2;scannerRow=1;}
        else settingsEditing=true;
      }else if(page==Display::RFPage){
        if(settingsEditing){settingsEditing=false;RFSettings::save();}
        else if(settingsRow==RFSettings::Rows-1){page=6;settingsRow=1;}
        else settingsEditing=true;
      }else if(page==7){
        if(settingsRow==1){Logger::write("INFO","ESP Neustart am Gerät");delay(100);ESP.restart();}
        else page=-1;
      }else if(page==6){
        if(settingsRow==2)page=-1;
        else {page=settingsRow==0?Display::EncoderPage:Display::RFPage;settingsRow=0;settingsEditing=false;}
      }else if(page==Display::EncoderPage){
        if(settingsEditing){settingsEditing=false;EncoderLED::save();}
        else if(settingsRow==2){EncoderLED::save();page=6;settingsRow=0;}
        else settingsEditing=true;
      }else{
        page=page==-1?(selected==Display::DiagnosticsMenuIndex?Display::DiagnosticsPage:selected):-1;
        if(page==Display::DiagnosticsPage){remoteAction=2;remoteTestResult=TxTimingTest::NoResult;}
        if(page==0||page==6||page==7||page==Display::RFPage){settingsRow=0;settingsEditing=false;}
        if(page==1||page==2||page==3){scannerRow=0;profileDraft=-1;}
      }
      render();
    }
  }
  const bool rawWasRunning=Sniffer::state().running;
  Sniffer::tick();
  if(page==2 && rawWasRunning && !Sniffer::state().running)render();
  Logger::flushSerial();
  static uint32_t lastScanPaint=0;
  const uint32_t paintInterval=RFSettings::displayInterval();
  if((page==1||page==3) && paintInterval && millis()-lastScanPaint>=paintInterval){
    lastScanPaint=millis();
    if(page==3)Display::updateSpectrum(scannerRow,profileDraft);else Display::updateScanner();
  }
  EncoderLED::tick();
  WebAdmin::tick();
  if(!Sniffer::state().running&&!Scanner::state().running&&SignalCatalog::refreshIfDirty(fsOK)){
    // A changed sort order must never leave the selection on another file.
    if(page==0||page==Display::RemoteDetailPage){page=0;settingsRow=0;render();}
  }
  static bool previousSetup=WebAdmin::isSetup(), previousConnected=WebAdmin::connected();
  if(previousSetup!=WebAdmin::isSetup() || previousConnected!=WebAdmin::connected()){
    previousSetup=WebAdmin::isSetup();previousConnected=WebAdmin::connected();render();
  }
  delay(1);
}
