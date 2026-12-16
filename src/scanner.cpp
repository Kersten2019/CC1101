#include "scanner.h"
#include "radio.h"
#include "logger.h"
#include <Arduino.h>
namespace Scanner {
namespace {
State s;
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
uint32_t frequency(unsigned i){
  uint32_t f=StartHz+i*StepHz;
  return f>EndHz?EndHz:f;
}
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
const State& state(){return s;}
void resetPeak(){s.peakValid=false;s.peakFrequency=0;s.peak=0;for(unsigned i=0;i<Count;i++)validPeaks[i]=false;resetLogWindow();if(s.running)Logger::write("INFO","Scanner Peak Reset");}
void start(){
  if(s.running)return;
  s=State{};index=0;resetPeak();
  for(unsigned i=0;i<Count;i++)validBins[i]=false;
  int rc=Radio::prepareScan();
  if(rc){fail(rc);return;}
  s.running=true;
  if(tune()){resetLogWindow();Logger::write("INFO","Scanner gestartet: 433.050-434.790 MHz, 25 kHz, RX");}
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
  if(++index==Count){index=0;s.sweeps++;}
  if(millis()-lastLog>=LogIntervalMs)logWindow("Scan");
  tune();
}
bool sample(unsigned i,float& value){
  if(i>=Count||!validBins[i])return false;
  value=bins[i];return true;
}
bool peakSample(unsigned i,float& value){
  if(i>=Count||!validPeaks[i])return false;
  value=peakBins[i];return true;
}
}
