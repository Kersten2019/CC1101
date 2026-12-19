#pragma once
#include <Arduino.h>
namespace RFSettings {
constexpr int Rows=11;
void begin();
String label(int row);
String value(int row);
void change(int row,int delta);
void save();
void defaults();
float bandwidth();
int threshold();
uint32_t sampleInterval(bool fixed);
uint32_t displayInterval();
uint8_t lnaBits();
uint8_t dvgaBits();
uint8_t agcBits();
bool ook();
uint32_t fixedHz();
void changeRmt(int row,int delta);
void resetRmt();
void saveRmt();
uint8_t rmtFilterUs();
uint16_t rmtIdleUs();
}
