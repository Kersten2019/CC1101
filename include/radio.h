#pragma once
#include <stdint.h>
namespace Radio {
constexpr float DefaultFrequencyMHz=433.92f;
int begin();
int status();
int prepareScan();
int tuneScan(uint32_t hz);
float scanRSSI();
int stopScan();
}
