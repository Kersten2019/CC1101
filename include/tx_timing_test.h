#pragma once
#include <stdint.h>
namespace TxTimingTest {
constexpr uint32_t FrequencyHz=433920000;
constexpr int8_t PowerDbm=-10;
constexpr unsigned Pairs=8, Bursts=5;
constexpr uint32_t GapMs=200;
constexpr uint32_t MinBitTenths=2000, MaxBitTenths=10000;
constexpr int NoResult=-99999;
// Isolated timing test: no captured payload, preamble, or frame supplied to TX.
inline bool eligible(uint32_t hz,bool ook,uint32_t bitTenths){
  return hz==FrequencyHz&&ook&&bitTenths>=MinBitTenths&&bitTenths<=MaxBitTenths;
}
inline uint16_t symbolUs(uint32_t bitTenths){
  return bitTenths>=MinBitTenths&&bitTenths<=MaxBitTenths?uint16_t((bitTenths+5)/10):0;
}
inline uint32_t burstUs(uint16_t us){return 2U*Pairs*us;}
inline uint32_t nominalTestUs(uint16_t us){return Bursts*burstUs(us)+(Bursts-1)*GapMs*1000U;}
}
