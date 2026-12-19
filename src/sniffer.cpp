#include "sniffer.h"
#include "board_pins.h"
#include "radio.h"
#include "scanner.h"
#include "rf_settings.h"
#include "logger.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <driver/gpio.h>
#include <esp_timer.h>

namespace Sniffer {
namespace {
constexpr uint32_t RingSize=4096;
struct EdgeRecord { uint32_t us, word; };
DRAM_ATTR EdgeRecord ring[RingSize];
portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
volatile uint32_t head=0, tail=0, lost=0, lastEdge=0, firstEdge=0, edgeErrors=0;
volatile bool armed=false, haveEdge=false, lastHigh=false;
Pulse* capture=nullptr;
uint32_t count=0, elapsed=0;
bool running=false;
int error=0;
void IRAM_ATTR edge(){
  const uint32_t now=(uint32_t)esp_timer_get_time();
  const bool high=gpio_get_level((gpio_num_t)RF_GDO0);
  portENTER_CRITICAL_ISR(&mux);
  if(armed){
    if(haveEdge){
      const uint32_t duration=now-lastEdge;
      if(high==lastHigh)edgeErrors++;
      const uint32_t next=(head+1)&(RingSize-1);
      if(next==tail || duration>0x7fffffffU)lost++;
      else {ring[head]={now-firstEdge,(duration<<1)|(lastHigh?1U:0U)};head=next;}
    }
    else firstEdge=now;
    lastEdge=now;lastHigh=high;haveEdge=true;
  }
  portEXIT_CRITICAL_ISR(&mux);
}
}
bool start(){
  if(running)return true;
  Scanner::stop();
  if(!capture)capture=(Pulse*)heap_caps_malloc(Capacity*sizeof(Pulse),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!capture){error=-1;Logger::write("ERROR","RAW PSRAM allocation failed");return false;}
  error=Radio::prepareScan();
  if(!error)error=Radio::tuneScan(RFSettings::fixedHz());
  if(error){Radio::stopScan();Logger::write("ERROR","RAW RX Fehler: "+String(error));return false;}
  count=elapsed=0;
  pinMode(RF_GDO0,INPUT);
  portENTER_CRITICAL(&mux);
  head=tail=lost=edgeErrors=0;haveEdge=false;armed=true;
  portEXIT_CRITICAL(&mux);
  attachInterrupt(digitalPinToInterrupt(RF_GDO0),edge,CHANGE);
  running=true;
  Logger::write("INFO","RAW Puffer: 2 MiB PSRAM; Kapazitaet="+String(Capacity));
  Logger::write("INFO","RAW RX gestartet; GDO0 GPIO "+String(RF_GDO0)+"; "+String(RFSettings::fixedHz())+" Hz");
  return true;
}
void tick(){
  if(!capture)return;
  // Drain bounded batches without accessing PSRAM inside the ISR.
  for(unsigned i=0;i<RingSize && count<Capacity;i++){
    EdgeRecord record;
    portENTER_CRITICAL(&mux);
    if(tail==head){portEXIT_CRITICAL(&mux);break;}
    record=ring[tail];tail=(tail+1)&(RingSize-1);
    portEXIT_CRITICAL(&mux);
    uint32_t duration=record.word>>1;
    elapsed=record.us;
    capture[count++]={elapsed,duration,(record.word&1)!=0};
  }
  if(running && count==Capacity)stop();
}
void stop(){
  if(!running)return;
  portENTER_CRITICAL(&mux);armed=false;portEXIT_CRITICAL(&mux);
  detachInterrupt(digitalPinToInterrupt(RF_GDO0));
  running=false;
  tick();
  // Discard pending intervals beyond capacity, never overwrite stored data.
  portENTER_CRITICAL(&mux);tail=head;portEXIT_CRITICAL(&mux);
  error=Radio::stopScan();
  if(count==Capacity)Logger::write("INFO","RAW Puffer voll: automatischer Stopp");
  auto s=state();
  Logger::write(error?"ERROR":"INFO","RAW Stop: Pulse="+String(s.count)+"; ISR Verlust="+String(s.dropped)+"; Flankenfehler="+String(s.edgeErrors)+"; ueberschrieben="+String(s.overwritten)+"; RF="+String(error));
}
State state(){
  portENTER_CRITICAL(&mux);uint32_t drops=lost, errors=edgeErrors;portEXIT_CRITICAL(&mux);
  return {running,count,drops,0,elapsed,error,errors};
}
bool pulse(uint32_t index,Pulse& out){
  if(running||!capture||index>=count)return false;
  out=capture[index];return true;
}
}
