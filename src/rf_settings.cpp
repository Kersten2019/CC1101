#include "rf_settings.h"
#include "logger.h"
#include <Preferences.h>
namespace RFSettings {
namespace {
Preferences prefs;
bool ready=false;
struct Config {uint8_t preset=1,bw=1,lna=0,dvga=0,agc=0,mod=0;uint16_t freq=174;};
Config c;
int8_t trigger=-80;
uint8_t intervalIndex=4, displayIndex=2, filterIndex=0, idleIndex=3;
const uint16_t idleTimes[]={5000,10000,20000,30000};
const uint32_t displayIntervals[]={100,250,500,1000,0};
const char* displayNames[]={"Schnell (100 ms)","Normal (250 ms)","RX (500 ms)","Langsam (1 s)","Statisch"};
const uint8_t intervals[]={1,3,5,10};
const char* presets[]={"Empfindlich","Standard","Nahbereich","Individuell"};
const char* gains[]={"Maximum","Hoch","Mittel","Niedrig"};
const char* agcs[]={"Automatisch","Analog halten","Alles halten"};
const char* mods[]={"OOK / ASK","2-FSK"};
const unsigned widths[]={58,135,270,541};
int wrap(int v,int d,int n){return ((v+d)%n+n)%n;}
void preset(int p){
 c.preset=p;
 if(p==3)return;
 c.bw=p;c.lna=p==2?3:0;c.dvga=p==2?3:0;c.agc=0;c.mod=0;
}
}
void begin(){
 ready=prefs.begin("rfsettings",false);
 if(ready){trigger=constrain((int)prefs.getChar("trigger",-80),-110,-20);intervalIndex=prefs.getUChar("sample",4)%5;displayIndex=prefs.getUChar("display",2)%5;filterIndex=prefs.getUChar("rmtfilter",0)%4;idleIndex=prefs.getUChar("rmtidle",3)%4;}
 if(ready&&prefs.getBytesLength("config")==sizeof(c)){
   Config saved;
   if(prefs.getBytes("config",&saved,sizeof(saved))==sizeof(saved)&&saved.preset<4&&saved.bw<4&&saved.lna<4&&saved.dvga<4&&saved.agc<3&&saved.mod<2&&saved.freq<=348)c=saved;
 }
}
String label(int row){
 const char* labels[]={"Empfangsprofil","Bandbreite","Empfangsverst. max.","Digitalverst. max.","Verstärkungsregelung","Signalart","Festfrequenz","Signalschwelle","Messintervall","Display-Update","Zurück"};
 return row>=0&&row<Rows?labels[row]:"";
}
String value(int row){
 switch(row){
 case 0:return presets[c.preset];
 case 1:return String(widths[c.bw])+" kHz";
 case 2:return gains[c.lna];
 case 3:return gains[c.dvga];
 case 4:return agcs[c.agc];
 case 5:return mods[c.mod];
 case 6:return String(fixedHz()/1000000.0,3)+" MHz";
 case 7:return String(trigger)+" dBm";
 case 8:return intervalIndex==4?String("Auto (1 / 3 ms)"):String(intervals[intervalIndex])+" ms";
 case 9:return displayNames[displayIndex];
 default:return "";
 }
}
void change(int row,int delta){
 if(!delta)return;
 // Hardware reports negative steps clockwise. Normalize editing here.
 const int clockwise=-delta;
 switch(row){
 case 0:preset(wrap(c.preset,clockwise,4));break;
 case 1:c.bw=wrap(c.bw,clockwise,4);c.preset=3;break;
 case 2:c.lna=wrap(c.lna,-clockwise,4);c.preset=3;break;
 case 3:c.dvga=wrap(c.dvga,-clockwise,4);c.preset=3;break;
 case 4:c.agc=wrap(c.agc,clockwise,3);c.preset=3;break;
 case 5:c.mod=wrap(c.mod,clockwise,2);c.preset=3;break;
 case 6:c.freq=constrain((int)c.freq+clockwise,0,348);break;
 case 7:trigger=constrain((int)trigger+clockwise,-110,-20);break;
 case 8:intervalIndex=wrap(intervalIndex,clockwise,5);break;
 case 9:displayIndex=wrap(displayIndex,clockwise,5);break;
 }
}
void save(){
 if(ready&&prefs.putBytes("config",&c,sizeof(c))==sizeof(c)&&prefs.putChar("trigger",trigger)==1&&prefs.putUChar("sample",intervalIndex)==1&&prefs.putUChar("display",displayIndex)==1)Logger::write("INFO","RF Einstellungen gespeichert: "+value(0));
 else Logger::write("WARN","RF Einstellungen nicht gespeichert");
}
void defaults(){c=Config{};}
void changeRmt(int row,int delta){if(row==1)filterIndex=wrap(filterIndex,-delta,4);if(row==2)idleIndex=wrap(idleIndex,-delta,4);}
void resetRmt(){filterIndex=0;idleIndex=3;}
void saveRmt(){if(ready&&prefs.putUChar("rmtfilter",filterIndex)==1&&prefs.putUChar("rmtidle",idleIndex)==1)Logger::write("INFO","Sniffer Einstellungen gespeichert");else Logger::write("WARN","Sniffer Einstellungen nicht gespeichert");}
uint32_t sampleInterval(bool fixed){return intervalIndex==4?(fixed?1:3):intervals[intervalIndex];}
uint32_t displayInterval(){return displayIntervals[displayIndex];}
int threshold(){return trigger;}
float bandwidth(){return widths[c.bw];}
uint8_t lnaBits(){const uint8_t levels[]={0,2,4,7};return levels[c.lna]<<3;}
uint8_t dvgaBits(){return c.dvga<<6;}
uint8_t agcBits(){const uint8_t modes[]={0,8,12};return modes[c.agc];}
bool ook(){return c.mod==0;}
uint8_t rmtFilterUs(){return filterIndex;}
uint16_t rmtIdleUs(){return idleTimes[idleIndex];}
uint32_t fixedHz(){return 433050000UL+5000UL*c.freq;}
}
