#pragma once
#include <Arduino.h>
namespace RFSettings {
constexpr int Rows=9;
void begin();
String label(int row);
String value(int row);
void change(int row,int delta);
void save();
void defaults();
float bandwidth();
int threshold();
uint8_t lnaBits();
uint8_t dvgaBits();
uint8_t agcBits();
bool ook();
uint32_t fixedHz();
}
