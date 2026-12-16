#include "encoder_led.h"
#include "board_pins.h"
#include "logger.h"
#include <Arduino.h>
#include <Preferences.h>
#include <Adafruit_NeoPixel.h>

namespace EncoderLED {
namespace {
Adafruit_NeoPixel pixels(ENC_LED_COUNT,ENC_LED_PIN,NEO_GRB+NEO_KHZ800);
Preferences prefs;
bool prefsOK=false, changed=false;
int selectedMode=11, level=25;
uint16_t hue=0;
uint32_t lastFrame=0;
const char* names[ModeCount]={"Aus","Rot","Gruen","Blau","Gelb","Orange","Cyan","Magenta","Violett","Weiss","Warmweiss","Regenbogen"};
const uint32_t colors[11]={0x000000,0xFF0000,0x00FF00,0x0000FF,0xFFFF00,0xFF6000,0x00FFFF,0xFF00FF,0x8000FF,0xFFFFFF,0xFFB060};
void draw(){
  pixels.setBrightness((level*255+50)/100);
  for(unsigned i=0;i<ENC_LED_COUNT;++i){
    uint32_t color=selectedMode==11?pixels.ColorHSV(uint16_t(hue+i*(65536UL/ENC_LED_COUNT))):colors[selectedMode];
    pixels.setPixelColor(i,color);
  }
  pixels.show();
}
}
void begin(){
  pixels.begin();
  prefsOK=prefs.begin("encoderled",false);
  if(prefsOK){
    selectedMode=constrain((int)prefs.getUChar("mode",11),0,ModeCount-1);
    level=constrain((int)prefs.getUChar("level",25),0,100);
    level=(level/5)*5;
  }
  draw();
  Logger::write("INFO","Encoder LED initialisiert");
}
void tick(){
  if(selectedMode!=11||level==0)return;
  uint32_t now=millis();
  if(now-lastFrame>=35){
    lastFrame=now;
    hue-=512;
    draw();
  }
}
int mode(){return selectedMode;}
int brightness(){return level;}
const char* name(){return names[selectedMode];}
void changeMode(int delta){
  int next=((selectedMode+delta)%ModeCount+ModeCount)%ModeCount;
  if(next!=selectedMode){selectedMode=next;changed=true;draw();}
}
void changeBrightness(int delta){
  int next=constrain(level+delta*5,0,100);
  if(next!=level){level=next;changed=true;draw();}
}
void save(){
  if(!changed)return;
  if(prefsOK&&prefs.putUChar("mode",selectedMode)==1&&prefs.putUChar("level",level)==1){
    changed=false;
    Logger::write("INFO","Encoder LED Einstellungen gespeichert");
  }else Logger::write("WARN","Encoder LED Einstellungen nicht gespeichert");
}
}
