#include "scanner.h"
#include "radio.h"
#include "logger.h"
#include "sync.h"
#include "rf_settings.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
namespace Scanner {
namespace {
State s;
constexpr unsigned Capacity=(2UL*1024*1024)/sizeof(Measurement);
Measurement* capture=nullptr;
unsigned captureNext=0,captureCount=0,captureLost=0;
bool activeEvent=false;
uint32_t eventStart=0,eventLast=0,eventHz=0;
float eventPeak=-200;
uint32_t captureStart=0,lastSampleUs=0,maxGapUs=0,maxRevisitUs=0,totalSamples=0;
uint32_t lastBinUs[Count]={};bool seenBin[Count]={};bool haveSample=false;
TaskHandle_t worker=nullptr;
esp_timer_handle_t wakeTimer=nullptr;
// Timer callback only wakes the worker; all SPI and state access stays in task context.
void wakeWorker(void*){if(worker)xTaskNotifyGive(worker);}
void workerLoop(void*){for(;;){ulTaskNotifyTake(pdTRUE,portMAX_DELAY);tick();}}
void finishEvent(bool stopped=false){
  if(!activeEvent)return;
  Logger::write("INFO",String("Signal #")+s.events+": "+String(eventHz/1000000.0,3)+" MHz, peak="+String(eventPeak,1)+" dBm, beobachtet="+String(eventLast-eventStart)+" ms"+(stopped?" (Stop)":""));
  activeEvent=false;
}
void observe(float r,uint32_t hz){
  const uint32_t now=millis(), us=micros();
  if(haveSample){uint32_t gap=us-lastSampleUs;if(gap>maxGapUs)maxGapUs=gap;}
  lastSampleUs=us;haveSample=true;++totalSamples;
  s.samples=totalSamples;s.maxGapUs=maxGapUs;
  const auto p=profile();unsigned bin=(hz-p.startHz+StepHz-1)/StepHz;
  if(bin<Count){if(seenBin[bin]){uint32_t gap=us-lastBinUs[bin];if(gap>maxRevisitUs)maxRevisitUs=gap;}lastBinUs[bin]=us;seenBin[bin]=true;}
  if(capture){
    capture[captureNext]={us-captureStart,hz,r};
    captureNext=(captureNext+1)%Capacity;
    if(captureCount<Capacity)++captureCount;else ++captureLost;
  }
  // Event durations are meaningful only without retuning.
  if(profile().count!=1)return;
  if(activeEvent&&now-eventLast>=50)finishEvent();
  if(!activeEvent&&r>=RFSettings::threshold()){
    activeEvent=true;++s.events;eventStart=eventLast=now;eventPeak=r;eventHz=hz;
  }else if(activeEvent&&r>=RFSettings::threshold()-5){
    eventLast=now;if(r>eventPeak)eventPeak=r;
  }
}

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
uint32_t dueUs=0;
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
constexpr uint32_t SettleMs=8;
uint32_t sampleMs=3;

void fail(int error){
  finishEvent(true);
  s.running=false;
  s.error=error;
  Radio::stopScan();
  Logger::write("ERROR","Scanner RF Fehler="+String(error));
}
bool tune(){
  int rc=Radio::tuneScan(frequency(index));
  if(rc){fail(rc);return false;}
  readings=0;localPeak=-200;
  dueUs=micros()+SettleMs*1000UL;
  return true;
}
}
Profile profile(){Sync::Guard lock(Sync::scan);Profile p=profiles[profileIndex];if(profileIndex==3)p.startHz=p.endHz=RFSettings::fixedHz();return p;}
uint32_t frequency(unsigned i){
  uint32_t f=profile().startHz+i*StepHz;
  return f>profile().endHz?profile().endHz:f;
}
void begin(){
  capture=(Measurement*)heap_caps_malloc(Capacity*sizeof(Measurement),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  Logger::write(capture?"INFO":"WARN",capture?"RF Messpuffer: 2 MiB PSRAM":"RF Messpuffer nicht verfügbar");
  prefsOK=prefs.begin("rfscan",false);
  if(prefsOK)profileIndex=prefs.getUChar("profile",0)%4;
  s.frequency=profile().startHz;
  Logger::write("INFO",String("Scanner Profil: ")+profile().name);
  if(xTaskCreatePinnedToCore(workerLoop,"rf-rx",6144,nullptr,3,&worker,1)!=pdPASS){worker=nullptr;Logger::write("ERROR","RF Task konnte nicht starten");}
  else {
    esp_timer_create_args_t args{};
    args.callback=&wakeWorker;
    args.dispatch_method=ESP_TIMER_TASK;
    args.name="rf-wake";
    esp_err_t rc=esp_timer_create(&args,&wakeTimer);
    if(rc==ESP_OK)rc=esp_timer_start_periodic(wakeTimer,1000);
    if(rc!=ESP_OK){
      if(wakeTimer){esp_timer_delete(wakeTimer);wakeTimer=nullptr;}
      vTaskDelete(worker);worker=nullptr;
      Logger::write("ERROR","RF Timer konnte nicht starten: "+String((int)rc));
    }else Logger::write("INFO","RF Task gestartet, Core 1, Prioritaet 3; esp_timer 1000 us");
  }
}
unsigned selectedProfile(){Sync::Guard lock(Sync::scan);return profileIndex;}
const char* profileName(unsigned selection){return profiles[selection%4].name;}
void selectProfile(unsigned selection){Sync::Guard lock(Sync::scan);
  if(selection>=4||selection==profileIndex)return;
  if(s.running)stop();
  profileIndex=selection;
  s=State{};s.frequency=profile().startHz;
  resetPeak();
  for(unsigned i=0;i<Count;i++)validBins[i]=false;
  if(!prefsOK||prefs.putUChar("profile",profileIndex)!=1)
    Logger::write("WARN","Scanner Profil nicht gespeichert");
  Logger::write("INFO",String("Scanner Profil: ")+profile().name);
}
State state(){Sync::Guard lock(Sync::scan);State result=s;
  if(haveSample&&totalSamples&&s.samples){const uint32_t elapsed=lastSampleUs-captureStart;if(elapsed)result.rate=(uint64_t)totalSamples*1000000ULL/elapsed;}
  return result;
}
void resetPeak(){Sync::Guard lock(Sync::scan);s.peakValid=false;s.peakFrequency=0;s.peak=0;for(unsigned i=0;i<Count;i++)validPeaks[i]=false;resetLogWindow();if(s.running)Logger::write("INFO","Scanner Peak Reset");}
void start(){Sync::Guard lock(Sync::scan);
  if(!worker){Logger::write("ERROR","RF Task nicht bereit");return;}
  if(s.running)return;
  captureNext=captureCount=captureLost=0;activeEvent=false;
  captureStart=micros();lastSampleUs=maxGapUs=maxRevisitUs=totalSamples=0;haveSample=false;
  for(unsigned i=0;i<Count;i++)seenBin[i]=false;
  sampleMs=RFSettings::sampleInterval(profile().count==1);
  s=State{};s.frequency=profile().startHz;index=0;resetPeak();
  for(unsigned i=0;i<Count;i++)validBins[i]=false;
  int rc=Radio::prepareScan();
  if(rc){fail(rc);return;}
  s.running=true;
  if(tune()){resetLogWindow();Logger::write("INFO",String("Scanner gestartet: ")+profile().name+" "+String(profile().startHz/1000000.0,3)+"-"+String(profile().endHz/1000000.0,3)+" MHz, RX; Abtastung="+String(sampleMs)+" ms");}
}
void stop(){Sync::Guard lock(Sync::scan);
  if(!s.running)return;
  finishEvent(true);
  logWindow("Stop");
  s.running=false;
  s.error=Radio::stopScan();
  Logger::write(s.error?"ERROR":"INFO","Scanner gestoppt, RF="+String(s.error));
  Logger::write("INFO",String("RF Puffer: ")+captureCount+" Werte, ueberschrieben="+captureLost+"; max. RX Messluecke="+String(maxGapUs/1000.0,1)+" ms"+"; max. Frequenz-Wiederkehr="+String(maxRevisitUs/1000.0,1)+" ms; Samples="+String(totalSamples));
  Logger::write("INFO",String("RF Timing: Rate=")+state().rate+"/s; verpasste Intervalle="+String(s.missedIntervals));
}
void tick(){Sync::Guard lock(Sync::scan);
  const uint32_t nowUs=micros();
  if(!s.running || (int32_t)(nowUs-dueUs)<0)return;
  // Absolute deadlines avoid accumulating SPI execution time into each period.
  const uint32_t period=sampleMs*1000UL;
  float r=Radio::scanRSSI();
  const uint32_t readUs=micros();
  const uint32_t skipped=(readUs-dueUs)/period;
  s.missedIntervals+=skipped;
  dueUs+=(skipped+1)*period;
  const uint32_t hz=frequency(index);
  observe(r,hz);
  if(!s.peakValid||r>s.peak){s.peakValid=true;s.peak=r;s.peakFrequency=hz;}
  if(!validPeaks[index]||r>peakBins[index]){peakBins[index]=r;validPeaks[index]=true;}
  if(r>localPeak)localPeak=r;
  if(++readings<3)return;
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
  if(profile().count==1){readings=0;localPeak=-200;}
  else tune();
}
unsigned measurementCount(){Sync::Guard lock(Sync::scan);return captureCount;}
unsigned overwritten(){Sync::Guard lock(Sync::scan);return captureLost;}
bool measurement(unsigned i,Measurement& out){Sync::Guard lock(Sync::scan);
  if(!capture||i>=captureCount)return false;
  out=capture[(captureNext+Capacity-captureCount+i)%Capacity];return true;
}
bool sample(unsigned i,float& value){Sync::Guard lock(Sync::scan);
  if(i>=profile().count||!validBins[i])return false;
  value=bins[i];return true;
}
bool peakSample(unsigned i,float& value){Sync::Guard lock(Sync::scan);
  if(i>=profile().count||!validPeaks[i])return false;
  value=peakBins[i];return true;
}
}
