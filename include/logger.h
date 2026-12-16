#pragma once
#include <Arduino.h>
namespace Logger {
void write(const char* level,const String& message);
String snapshot();
void clear();
}
