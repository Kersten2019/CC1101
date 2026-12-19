#include "radio.h"
#include "sync.h"
#include "board_pins.h"
#include "logger.h"
#include "rf_settings.h"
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
}
