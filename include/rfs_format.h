#pragma once
#include <stdint.h>
#include <stddef.h>
namespace RfsFormat {
constexpr uint16_t Version=1, HeaderBytes=96;
constexpr size_t PulseBytes=9, BlockBytes=24, MaxNameBytes=64, CrcBytes=4;
inline void put16(uint8_t* p,uint16_t v){p[0]=v;p[1]=v>>8;}
inline void put32(uint8_t* p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=v>>(8*i);}
inline void put64(uint8_t* p,uint64_t v){for(unsigned i=0;i<8;i++)p[i]=v>>(8*i);}
inline uint16_t get16(const uint8_t* p){return uint16_t(p[0])|(uint16_t(p[1])<<8);}
inline uint32_t get32(const uint8_t* p){uint32_t v=0;for(unsigned i=0;i<4;i++)v|=uint32_t(p[i])<<(8*i);return v;}
inline uint32_t crc32(uint32_t crc,const uint8_t* data,size_t n){
  while(n--){crc^=*data++;for(unsigned i=0;i<8;i++)crc=(crc>>1)^((crc&1)?0xedb88320U:0U);}
  return crc;
}
inline uint64_t fileBytes(uint16_t nameBytes,uint32_t pulses,uint32_t blocks){return uint64_t(HeaderBytes)+nameBytes+uint64_t(pulses)*PulseBytes+uint64_t(blocks)*BlockBytes+CrcBytes;}
inline void pulse(uint8_t* p,uint32_t time,uint32_t duration,bool high,bool start){put32(p,time);put32(p+4,duration);p[8]=(high?1:0)|(start?2:0);}
inline void block(uint8_t* p,uint64_t time,uint32_t first,uint32_t count,uint32_t duration,uint32_t batch){put64(p,time);put32(p+8,first);put32(p+12,count);put32(p+16,duration);put32(p+20,batch);}
}
