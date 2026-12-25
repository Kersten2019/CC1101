#pragma once
#include <stdint.h>
namespace TxTimingTest {
constexpr uint32_t FrequencyHz=433920000;
constexpr int8_t PowerDbm=-30;
constexpr unsigned Pairs=8;
constexpr uint32_t MinBitTenths=2000, MaxBitTenths=10000;
constexpr int NoResult=-99999;
// Isolated timing test: no captured payload, preamble, or frame supplied to TX.
inline bool eligible(uint32_t hz,bool ook,uint32_t bitTenths){
  return hz==FrequencyHz&&ook&&bitTenths>=MinBitTenths&&bitTenths<=MaxBitTenths;
}
inline uint16_t symbolUs(uint32_t bitTenths){
  return bitTenths>=MinBitTenths&&bitTenths<=MaxBitTenths?uint16_t((bitTenths+5)/10):0;
}
}
