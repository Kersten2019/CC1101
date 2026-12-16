#include "radio.h"
#include "board_pins.h"
#include "logger.h"
#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>

namespace Radio {
namespace {
SPIClass radioSPI(HSPI);
CC1101 device = new Module(RF_CS, RF_GDO0, RADIOLIB_NC, RF_GDO2, radioSPI);
int initStatus=-1;
}
int begin(){
  pinMode(RF_SW1,OUTPUT);pinMode(RF_SW0,OUTPUT);
  digitalWrite(RF_SW1,HIGH);digitalWrite(RF_SW0,HIGH);
  radioSPI.begin(SPI_SCK_PIN,SPI_MISO_PIN,SPI_MOSI_PIN);
  initStatus=device.begin(DefaultFrequencyMHz);
  if(initStatus==0)device.standby();
  Logger::write(initStatus==0?"INFO":"ERROR","CC1101 init result="+String(initStatus));
  return initStatus;
}
int status(){return initStatus;}
int prepareScan(){
  if(initStatus)return initStatus;
  int rc=device.standby();
  if(rc)return rc;
  return device.setRxBandwidth(58.0f);
}
int tuneScan(uint32_t hz){
  int rc=device.setFrequency(hz/1000000.0f);
  if(rc)return rc;
  return device.receiveDirectAsync();
}
float scanRSSI(){return device.getRSSI();}
int stopScan(){
  if(initStatus)return initStatus;
  int rc=device.standby();
  if(rc)return rc;
  rc=device.setFrequency(DefaultFrequencyMHz);
  if(rc)return rc;
  rc=device.setRxBandwidth(135.0f);
  if(rc)return rc;
  return device.standby();
}
}
