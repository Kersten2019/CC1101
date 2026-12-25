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
// A deliberately short synthetic lab frame, independent of any recording.
struct Pair {uint8_t high,low;};
constexpr uint16_t ReferenceSymbolUs=400;
constexpr unsigned ReferenceFrames=3, ReferenceBursts=3;
constexpr Pair ReferenceFrame[]={
  {1,1},{1,1},{1,1},{1,1},{1,1},{1,1},{1,1},{1,11},
  {1,2},{2,1},{3,1},{1,3},{2,2},{3,16}
};
constexpr unsigned ReferencePairs=sizeof(ReferenceFrame)/sizeof(ReferenceFrame[0]);
constexpr unsigned ReferenceItems=ReferencePairs*ReferenceFrames;
static_assert(ReferenceItems<48,"Reference must fit ESP32-S3 RMT block including terminator");
inline uint32_t referenceFrameUs(){
  uint32_t symbols=0;
  for(const auto& pair:ReferenceFrame)symbols+=pair.high+pair.low;
  return symbols*ReferenceSymbolUs;
}
inline uint32_t burstUs(uint16_t us){return 2U*Pairs*us;}
inline uint32_t nominalTestUs(uint16_t us){return Bursts*burstUs(us)+(Bursts-1)*GapMs*1000U;}
}
