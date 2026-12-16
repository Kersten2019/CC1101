#pragma once
#include <Arduino.h>
#include <WiFi.h>
namespace WebAdmin {
void begin(bool storageReady,int radioResult,const char* version);
void tick();
bool isSetup();
bool connected();
bool ready();
String network();
String address();
String adminPassword();
}
