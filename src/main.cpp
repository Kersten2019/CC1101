#include <Arduino.h>
#include <RotaryEncoder.h>
#include <LittleFS.h>
#include "board_pins.h"
#include "web_admin.h"
#include "build_info.h"
#include "logger.h"
#include "display.h"
#include "radio.h"

constexpr char VERSION[] = "0.1.0-alpha.12";
RotaryEncoder encoder(ENC_A, ENC_B, RotaryEncoder::LatchMode::TWO03);
bool fsOK=false;
int radioStatus=-1, page=-1, selected=0, firstVisible=0;
bool rawKey=HIGH, stableKey=HIGH;
unsigned long keyChanged=0;
long lastPosition=0;
void render(){
  Display::render(VERSION,page,selected,firstVisible,fsOK,radioStatus);
}

void setup() {
  pinMode(POWER_EN,OUTPUT);digitalWrite(POWER_EN,HIGH);
  for(int p:{LCD_CS,SD_CS,RF_CS}){pinMode(p,OUTPUT);digitalWrite(p,HIGH);}
  Serial.begin(115200);delay(100);
  Serial.print(BuildInfo::report(VERSION));
  Logger::write("INFO",String("Firmware ")+VERSION+" gestartet");
  pinMode(ENC_KEY,INPUT_PULLUP);pinMode(USER_KEY,INPUT_PULLUP);
  Display::begin();
  radioStatus=Radio::begin();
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
      selected=constrain(selected+(int)delta,0,Display::MenuCount-1);
      if(selected<firstVisible)firstVisible=selected;
      if(selected>=firstVisible+Display::VisibleRows)firstVisible=selected-Display::VisibleRows+1;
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
