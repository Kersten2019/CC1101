#pragma once
#include <Arduino.h>
namespace Logger {
void write(const char* level,const String& message);
String snapshot();
uint32_t revision();
void clear();
void flushSerial();
}
