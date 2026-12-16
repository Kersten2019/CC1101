#include "scanner.h"
#include "radio.h"
#include "logger.h"
#include "rf_settings.h"
#include <Arduino.h>
#include <Preferences.h>
namespace Scanner {
namespace {
State s;
Profile profiles[]={
  {"Breit",433050000,434790000,71},
  {"Schmal",433720000,434120000,17},
  {"Fokus",433820000,434020000,9},
  {"Fest",433920000,433920000,1}
};
unsigned profileIndex=0;
Preferences prefs;
bool prefsOK=false;
unsigned index=0, readings=0;
uint32_t due=0;
float localPeak=-200;
constexpr uint32_t LogIntervalMs=5000;
uint32_t lastLog=0, windowFrequency=0;
float windowPeak=-200;
unsigned windowSamples=0;
void resetLogWindow(){windowPeak=-200;windowFrequency=0;windowSamples=0;lastLog=millis();}
void logWindow(const char* reason){
  if(!windowSamples)return;
  Logger::write("INFO",String("RF ")+reason+": peak="+String(windowPeak,1)+" dBm @ "+String(windowFrequency/1000000.0,3)+" MHz; max-hold="+(s.peakValid?String(s.peak,1)+" dBm @ "+String(s.peakFrequency/1000000.0,3)+" MHz":String("---"))+"; sweeps="+String(s.sweeps)+"; bins="+String(windowSamples));
  resetLogWindow();
}
float bins[Count];
bool validBins[Count]={};
float peakBins[Count];
bool validPeaks[Count]={};
constexpr uint32_t SettleMs=8, SampleMs=3;

void fail(int error){
  s.running=false;
  s.error=error;
  Radio::stopScan();
  Logger::write("ERROR","Scanner RF Fehler="+String(error));
}
bool tune(){
  int rc=Radio::tuneScan(frequency(index));
  if(rc){fail(rc);return false;}
  readings=0;localPeak=-200;
  due=millis()+SettleMs;
  return true;
}
}
const Profile& profile(){profiles[3].startHz=profiles[3].endHz=RFSettings::fixedHz();return profiles[profileIndex];}
uint32_t frequency(unsigned i){
  uint32_t f=profile().startHz+i*StepHz;
  return f>profile().endHz?profile().endHz:f;
}
void begin(){
  prefsOK=prefs.begin("rfscan",false);
  if(prefsOK)profileIndex=prefs.getUChar("profile",0)%4;
  s.frequency=profile().startHz;
  Logger::write("INFO",String("Scanner Profil: ")+profile().name);
}
void nextProfile(){
  if(s.running)stop();
  profileIndex=(profileIndex+1)%4;
  s=State{};s.frequency=profile().startHz;
  resetPeak();
  for(unsigned i=0;i<Count;i++)validBins[i]=false;
  if(!prefsOK||prefs.putUChar("profile",profileIndex)!=1)
    Logger::write("WARN","Scanner Profil nicht gespeichert");
  Logger::write("INFO",String("Scanner Profil: ")+profile().name);
}
const State& state(){return s;}
void resetPeak(){s.peakValid=false;s.peakFrequency=0;s.peak=0;for(unsigned i=0;i<Count;i++)validPeaks[i]=false;resetLogWindow();if(s.running)Logger::write("INFO","Scanner Peak Reset");}
void start(){
  if(s.running)return;
  s=State{};s.frequency=profile().startHz;index=0;resetPeak();
  for(unsigned i=0;i<Count;i++)validBins[i]=false;
  int rc=Radio::prepareScan();
  if(rc){fail(rc);return;}
  s.running=true;
  if(tune()){resetLogWindow();Logger::write("INFO",String("Scanner gestartet: ")+profile().name+" "+String(profile().startHz/1000000.0,3)+"-"+String(profile().endHz/1000000.0,3)+" MHz, RX");}
}
void stop(){
  if(!s.running)return;
  logWindow("Stop");
  s.running=false;
  s.error=Radio::stopScan();
  Logger::write(s.error?"ERROR":"INFO","Scanner gestoppt, RF="+String(s.error));
}
void tick(){
  if(!s.running || (int32_t)(millis()-due)<0)return;
  float r=Radio::scanRSSI();
  if(r>localPeak)localPeak=r;
  if(++readings<3){due=millis()+SampleMs;return;}
  s.frequency=frequency(index);s.rssi=localPeak;s.valid=true;
  bins[index]=localPeak;validBins[index]=true;
  if(!validPeaks[index]||localPeak>peakBins[index]){peakBins[index]=localPeak;validPeaks[index]=true;}
  if(!s.peakValid||localPeak>s.peak){
    s.peakValid=true;s.peak=localPeak;s.peakFrequency=s.frequency;
  }
  if(!windowSamples||localPeak>windowPeak){windowPeak=localPeak;windowFrequency=s.frequency;}
  ++windowSamples;
  if(++index==profile().count){index=0;if(profile().count>1)s.sweeps++;}
  if(millis()-lastLog>=LogIntervalMs)logWindow("Scan");
  if(profile().count==1){readings=0;localPeak=-200;due=millis()+SampleMs;}
  else tune();
}
bool sample(unsigned i,float& value){
  if(i>=profile().count||!validBins[i])return false;
  value=bins[i];return true;
}
bool peakSample(unsigned i,float& value){
  if(i>=profile().count||!validPeaks[i])return false;
  value=peakBins[i];return true;
}
}
