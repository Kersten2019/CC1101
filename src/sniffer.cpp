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
#include <driver/rmt.h>
#include <freertos/ringbuf.h>

namespace Sniffer {
namespace {
constexpr uint32_t RingSize=4096;
struct EdgeRecord { uint32_t us, word; };
DRAM_ATTR EdgeRecord ring[RingSize];
portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
volatile uint32_t head=0, tail=0, lost=0, lastEdge=0, firstEdge=0, edgeErrors=0;
volatile bool armed=false, haveEdge=false, lastHigh=false;
Pulse* capture=nullptr;
uint32_t count=0, elapsed=0, captureId=0, captureHz=0;
bool captureOok=false;
bool running=false, useRmt=true, rmtInstalled=false;
RingbufHandle_t rxBuffer=nullptr;
uint32_t blocks=0, emptyBlocks=0, minBlock=0, maxBlock=0, shortPulses=0;
uint64_t startedUs=0, stoppedUs=0, capturedUs=0;
Block* blockCapture=nullptr;
uint32_t blockRecords=0, blockRecordDrops=0, activeIdle=0, activeFilter=0;
void resetStats(){++captureId;if(!captureId)++captureId;captureHz=0;captureOok=false;blocks=emptyBlocks=minBlock=maxBlock=shortPulses=0;startedUs=stoppedUs=capturedUs=0;blockRecords=blockRecordDrops=activeIdle=activeFilter=0;}
constexpr rmt_channel_t RxChannel=RMT_CHANNEL_4;
constexpr unsigned RxBytes=32768;
void closeRmt(){if(rmtInstalled){rmt_rx_stop(RxChannel);rmt_driver_uninstall(RxChannel);}rmtInstalled=false;rxBuffer=nullptr;}
int openRmt(){
  rmt_config_t c={};c.rmt_mode=RMT_MODE_RX;c.channel=RxChannel;c.gpio_num=(gpio_num_t)RF_GDO0;c.clk_div=80;c.mem_block_num=2;
  // Legacy filter threshold uses undivided 80 MHz APB ticks (8 bit).
  c.rx_config.filter_en=RFSettings::rmtFilterUs()!=0;
  c.rx_config.filter_ticks_thresh=RFSettings::rmtFilterUs()*80U;
  c.rx_config.idle_threshold=RFSettings::rmtIdleUs();
  int rc=rmt_config(&c);if(rc)return rc;
  rc=rmt_driver_install(RxChannel,RxBytes,0);if(rc)return rc;rmtInstalled=true;
  rc=rmt_get_ringbuf_handle(RxChannel,&rxBuffer);if(!rc && !rxBuffer)rc=ESP_FAIL;
  if(!rc)rc=rmt_rx_start(RxChannel,true);
  if(rc)closeRmt();return rc;
}
void drainRmt(bool flush=false){
  if(!rxBuffer)return;
  for(unsigned b=0;(flush || b<16) && count<Capacity;b++){
    size_t bytes=0;auto* items=(rmt_item32_t*)xRingbufferReceive(rxBuffer,&bytes,0);if(!items)break;
    const uint64_t readUs=esp_timer_get_time()-startedUs;
    const uint64_t beforeUs=capturedUs;
    bool first=true;const uint32_t before=count;
    for(size_t i=0;i<bytes/sizeof(rmt_item32_t) && count<Capacity;i++){
      auto append=[&](uint32_t d,bool high){if(!d||count==Capacity)return;if(!first && capture[count-1].high==high)edgeErrors++;capturedUs+=d;if(d<=2)shortPulses++;elapsed+=d;capture[count++]={elapsed,d,high,first};first=false;};
      append(items[i].duration0,items[i].level0);append(items[i].duration1,items[i].level1);
    }
    const uint32_t n=count-before;
    if(n){blocks++;if(!minBlock||n<minBlock)minBlock=n;if(n>maxBlock)maxBlock=n;}else emptyBlocks++;
    if(blockCapture && blockRecords<BlockCapacity)blockCapture[blockRecords++]={readUs,before,n,(uint32_t)(capturedUs-beforeUs),b};
    else blockRecordDrops++;
    vRingbufferReturnItem(rxBuffer,items);
  }
}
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
void toggleBackend(){if(!running){useRmt=!useRmt;count=elapsed=0;resetStats();portENTER_CRITICAL(&mux);lost=edgeErrors=0;portEXIT_CRITICAL(&mux);error=0;}}
bool start(){
  if(running)return true;
  Scanner::stop();
  if(!capture)capture=(Pulse*)heap_caps_malloc(Capacity*sizeof(Pulse),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!capture){error=-1;Logger::write("ERROR","RAW PSRAM allocation failed");return false;}
  if(useRmt && !blockCapture)blockCapture=(Block*)heap_caps_malloc(BlockCapacity*sizeof(Block),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(useRmt && !blockCapture){error=-1;Logger::write("ERROR","RMT Blockdiagnose PSRAM allocation failed");return false;}
  const uint32_t hz=RFSettings::fixedHz();const bool ook=RFSettings::ook();
  error=Radio::prepareScan();
  if(!error)error=Radio::tuneScan(hz);
  if(error){Radio::stopScan();Logger::write("ERROR","RAW RX Fehler: "+String(error));return false;}
  count=elapsed=0;resetStats();captureHz=hz;captureOok=ook;
  if(useRmt){activeIdle=RFSettings::rmtIdleUs();activeFilter=RFSettings::rmtFilterUs();}
  pinMode(RF_GDO0,INPUT);
  portENTER_CRITICAL(&mux);
  head=tail=lost=edgeErrors=0;haveEdge=false;armed=!useRmt;
  portEXIT_CRITICAL(&mux);
  startedUs=esp_timer_get_time();
  if(useRmt){error=openRmt();if(error){Radio::stopScan();Logger::write("ERROR","RMT Start Fehler: "+String(error));return false;}}
  else attachInterrupt(digitalPinToInterrupt(RF_GDO0),edge,CHANGE);
  Logger::write("INFO",useRmt?String("RAW Backend: RMT; 1 us; Idle ")+RFSettings::rmtIdleUs()+" us; Filter "+RFSettings::rmtFilterUs()+" us":String("RAW Backend: GPIO"));
  running=true;
  Logger::write("INFO","RAW Puffer: 2 MiB PSRAM; Kapazitaet="+String(Capacity));
  Logger::write("INFO","RAW RX gestartet; GDO0 GPIO "+String(RF_GDO0)+"; "+String(RFSettings::fixedHz())+" Hz");
  return true;
}
void tick(){
  if(!capture)return;
  if(useRmt){if(running){drainRmt();if(count==Capacity)stop();}return;}
  // Drain bounded batches without accessing PSRAM inside the ISR.
  for(unsigned i=0;i<RingSize && count<Capacity;i++){
    EdgeRecord record;
    portENTER_CRITICAL(&mux);
    if(tail==head){portEXIT_CRITICAL(&mux);break;}
    record=ring[tail];tail=(tail+1)&(RingSize-1);
    portEXIT_CRITICAL(&mux);
    uint32_t duration=record.word>>1;
    capturedUs+=duration;if(duration<=2)shortPulses++;
    elapsed=record.us;
    capture[count++]={elapsed,duration,(record.word&1)!=0};
  }
  if(running && count==Capacity)stop();
}
void stop(){
  if(!running)return;
  portENTER_CRITICAL(&mux);armed=false;portEXIT_CRITICAL(&mux);
  stoppedUs=esp_timer_get_time();
  if(useRmt){rmt_rx_stop(RxChannel);drainRmt(true);closeRmt();}
  else detachInterrupt(digitalPinToInterrupt(RF_GDO0));
  running=false;
  if(!useRmt)tick();
  // Discard pending intervals beyond capacity, never overwrite stored data.
  portENTER_CRITICAL(&mux);tail=head;portEXIT_CRITICAL(&mux);
  error=Radio::stopScan();
  if(count==Capacity)Logger::write("INFO","RAW Puffer voll: automatischer Stopp");
  auto s=state();
  Logger::write(error?"ERROR":"INFO","RAW Stop: Pulse="+String(s.count)+"; ISR Verlust="+String(s.dropped)+"; Flankenfehler="+String(s.edgeErrors)+"; ueberschrieben="+String(s.overwritten)+"; Bloecke="+String(blocks)+"; RF="+String(error));
  Logger::write("INFO","RAW Zeit: real="+String(s.wallUs/1000000.0,6)+" s; Intervalle="+String(s.capturedUs/1000000.0,6)+" s; Differenz="+String((double(s.wallUs)-double(s.capturedUs))/1000000.0,6)+" s");
  if(useRmt)Logger::write("INFO","RMT Bloecke: gueltig="+String(blocks)+"; leer="+String(emptyBlocks)+"; min="+String(minBlock)+"; max="+String(maxBlock)+"; Pulse <=2 us="+String(shortPulses));
  if(useRmt){const double nominal=(double(blocks)+emptyBlocks)*activeIdle/1000000.0;Logger::write("INFO","RMT Diagnose: Blockdatensaetze="+String(blockRecords)+"; nicht gespeichert="+String(blockRecordDrops)+"; Idle Modell="+String(nominal,6)+" s; Rest="+String((double(s.wallUs)-double(s.capturedUs))/1000000.0-nominal,6)+" s");}
}
State state(){
  portENTER_CRITICAL(&mux);uint32_t drops=lost, errors=edgeErrors;portEXIT_CRITICAL(&mux);
  return {running,count,drops,0,elapsed,error,errors,useRmt,blocks,emptyBlocks,minBlock,maxBlock,shortPulses,startedUs?((running?(uint64_t)esp_timer_get_time():stoppedUs)>=startedUs?(running?(uint64_t)esp_timer_get_time():stoppedUs)-startedUs:0):0,capturedUs,blockRecords,blockRecordDrops,activeIdle,activeFilter,captureId,captureHz,captureOok};
}
bool block(uint32_t index,Block& out){if(running||!blockCapture||index>=blockRecords)return false;out=blockCapture[index];return true;}
bool pulse(uint32_t index,Pulse& out){
  if(running||!capture||index>=count)return false;
  out=capture[index];return true;
}
}

