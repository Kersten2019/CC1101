#include "radio.h"
#include "sync.h"
#include "board_pins.h"
#include "logger.h"
#include "rf_settings.h"
#include "tx_timing_test.h"
#include <driver/rmt.h>
#include <esp_timer.h>
#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>

namespace Radio {
namespace {
SPIClass radioSPI(HSPI);
Module* module = new Module(RF_CS, RF_GDO0, RADIOLIB_NC, RF_GDO2, radioSPI);
CC1101 device = module;
int initStatus=-1;
bool gainHeld=false;
}
int begin(){Sync::Guard lock(Sync::spi);
  pinMode(RF_SW1,OUTPUT);pinMode(RF_SW0,OUTPUT);
  digitalWrite(RF_SW1,HIGH);digitalWrite(RF_SW0,HIGH);
  radioSPI.begin(SPI_SCK_PIN,SPI_MISO_PIN,SPI_MOSI_PIN);
  initStatus=device.begin(DefaultFrequencyMHz);
  if(initStatus==0)device.standby();
  Logger::write(initStatus==0?"INFO":"ERROR","CC1101 init result="+String(initStatus));
  return initStatus;
}
int status(){return initStatus;}
int prepareScan(){Sync::Guard lock(Sync::spi);
  if(initStatus)return initStatus;
  int rc=device.standby();
  if(rc)return rc;
  rc=device.setRxBandwidth(RFSettings::bandwidth());if(rc)return rc;
  rc=device.setOOK(RFSettings::ook());if(rc)return rc;
  rc=module->SPIsetRegValue(0x1B,RFSettings::lnaBits()|RFSettings::dvgaBits(),7,3);if(rc)return rc;
  rc=module->SPIsetRegValue(0x1D,0,3,2);if(rc)return rc;
  char buf[128];
  snprintf(buf,sizeof(buf),"RF RX: BW=%.0f kHz, %s; AGCCTRL2=%02X AGCCTRL1=%02X AGCCTRL0=%02X MDMCFG4=%02X; hold=%u",
    RFSettings::bandwidth(),RFSettings::ook()?"OOK":"2-FSK",module->SPIreadRegister(0x1B),module->SPIreadRegister(0x1C),module->SPIreadRegister(0x1D),module->SPIreadRegister(0x10),RFSettings::agcBits());
  Logger::write("INFO",buf);
  const uint8_t md4=module->SPIreadRegister(0x10), md3=module->SPIreadRegister(0x11);
  const float rate=(256.0f+md3)*(1UL<<(md4&15))*26000000.0f/268435456.0f;
  snprintf(buf,sizeof(buf),"RF Datenrate (26 MHz XOSC): %.1f bit/s; MDMCFG4=%02X MDMCFG3=%02X",rate,md4,md3);
  Logger::write("INFO",buf);
  return 0;
}
int tuneScan(uint32_t hz){Sync::Guard lock(Sync::spi);
  int rc=device.setFrequency(hz/1000000.0f);
  if(rc)return rc;
  rc=module->SPIsetRegValue(0x1D,0,3,2);if(rc)return rc;
  gainHeld=false;
  return device.receiveDirectAsync();
}
float scanRSSI(){Sync::Guard lock(Sync::spi);
  float r=device.getRSSI();
  if(!gainHeld&&RFSettings::agcBits()){
    int rc=module->SPIsetRegValue(0x1D,RFSettings::agcBits(),3,2);
    gainHeld=true;
    if(rc)Logger::write("ERROR","AGC halten fehlgeschlagen: "+String(rc));
  }
  return r;
}
int stopScan(){Sync::Guard lock(Sync::spi);
  if(initStatus)return initStatus;
  int rc=device.standby();
  if(rc)return rc;
  rc=module->SPIsetRegValue(0x1D,0,3,2);if(rc)return rc;
  rc=device.setFrequency(DefaultFrequencyMHz);
  if(rc)return rc;
  rc=device.setRxBandwidth(135.0f);
  if(rc)return rc;
  return device.standby();
}
namespace {
int runFixedTest(uint16_t us,bool reference){
  Sync::Guard lock(Sync::spi);
  if(initStatus)return initStatus;
  if(!us)return ESP_ERR_INVALID_ARG;
  const unsigned itemCount=reference?TxTimingTest::ReferenceItems:TxTimingTest::Pairs;
  const unsigned burstCount=reference?TxTimingTest::ReferenceBursts:TxTimingTest::Bursts;
  const String label=reference?"RMT TX Referenztest":"RMT TX Timingtest";
  // ESP32-S3: TX channels 0..3, RAW RX uses channel 4.
  constexpr rmt_channel_t channel=RMT_CHANNEL_2;
  int rc=device.standby();
  if(rc)return rc;
  rc=device.setFrequency(DefaultFrequencyMHz);
  if(!rc)rc=device.setOOK(true);
  if(!rc)rc=device.setOutputPower(TxTimingTest::PowerDbm);
  bool installed=false;
  if(!rc){
    rmt_config_t c={};
    c.rmt_mode=RMT_MODE_TX;c.channel=channel;c.gpio_num=(gpio_num_t)RF_GDO0;
    c.clk_div=80;c.mem_block_num=1;
    c.tx_config.loop_en=false;c.tx_config.carrier_en=false;
    c.tx_config.idle_output_en=true;c.tx_config.idle_level=RMT_IDLE_LEVEL_LOW;
    rc=rmt_config(&c);
    if(!rc){rc=rmt_driver_install(channel,0,0);installed=rc==0;}
  }
  unsigned completed=0;
  const int64_t startUs=esp_timer_get_time();
  Logger::write("INFO",label+" Start: "+String(us)+" us; Paare="+String(itemCount)+"; Bloecke="+String(burstCount)+"; Pause="+String(TxTimingTest::GapMs)+" ms; Leistung="+String(TxTimingTest::PowerDbm)+" dBm");
  if(!rc){
    // Fixed laboratory timing pattern only; never recorded bits.
    rmt_item32_t items[TxTimingTest::ReferenceItems]={};
    for(unsigned i=0;i<itemCount;i++){
      const TxTimingTest::Pair pair=reference?TxTimingTest::ReferenceFrame[i%TxTimingTest::ReferencePairs]:TxTimingTest::Pair{1,1};
      items[i].level0=1;items[i].duration0=us*pair.high;
      items[i].level1=0;items[i].duration1=us*pair.low;
    }
    for(unsigned i=0;i<burstCount && !rc;i++){
      rc=device.transmitDirectAsync();
      if(!rc){
        delay(2);
        Logger::write("INFO",label+" Block "+String(i+1));
        rc=rmt_write_items(channel,items,itemCount,false);
        if(!rc)rc=rmt_wait_tx_done(channel,pdMS_TO_TICKS(150));
      }
      if(rc)rmt_tx_stop(channel);
      // Radio remains in standby during the inter-burst gap.
      const int idle=device.standby();
      if(!rc)rc=idle;
      if(rc)break;
      ++completed;
      if(i+1<burstCount)delay(TxTimingTest::GapMs);
    }
  }
  if(installed)rmt_tx_stop(channel);
  const int standbyResult=device.standby();
  if(!rc)rc=standbyResult;
  if(installed){
    const int closeResult=rmt_driver_uninstall(channel);
    if(!rc)rc=closeResult;
  }
  pinMode(RF_GDO0,INPUT);
  if(!standbyResult){
    const int restore=device.setOOK(RFSettings::ook());
    if(!rc)rc=restore;
  }
  Logger::write(rc?"ERROR":"INFO",label+" Ende: Bloecke="+String(completed)+"/"+String(burstCount)+"; Dauer="+String((unsigned long)((esp_timer_get_time()-startUs)/1000))+" ms; Ergebnis="+String(rc));
  return rc;
}
}
int testTiming(uint32_t bitTenths){return runFixedTest(TxTimingTest::symbolUs(bitTenths),false);}
int testReference(){return runFixedTest(TxTimingTest::ReferenceSymbolUs,true);}
}
