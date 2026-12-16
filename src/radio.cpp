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
}
