#pragma once
#include <stdint.h>
#include <stddef.h>
namespace RfsFormat {
constexpr uint16_t Version=1, HeaderBytes=96, Version2=2, HeaderBytes2=112;
constexpr uint32_t FlagRaw=1;
constexpr size_t MaxSummaryBytes=12288, MaxSummaryRows=64;
constexpr size_t PulseBytes=9, BlockBytes=24, MaxNameBytes=64, CrcBytes=4;
// Portable ASCII filename stem; display name is still stored verbatim in the header.
constexpr size_t MaxStemBytes=32;
inline void filenameStem(const char* name,char (&out)[MaxStemBytes+1]){
  size_t used=0;bool separator=false;
  for(size_t i=0;name[i]&&used<MaxStemBytes;i++){
    const unsigned char c=name[i];const char* mapped=nullptr;char one[2]={char(c),0};
    if((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9'))mapped=one;
    else if(c==0xc3&&name[i+1]){
      switch((unsigned char)name[i+1]){
        case 0xa4:mapped="ae";break;case 0xb6:mapped="oe";break;case 0xbc:mapped="ue";break;
        case 0x84:mapped="Ae";break;case 0x96:mapped="Oe";break;case 0x9c:mapped="Ue";break;case 0x9f:mapped="ss";break;
      }
      if(mapped)i++;
    }
    if(!mapped){if(used)separator=true;continue;}
    const size_t count=mapped[1]?2:1;
    if(used+count+(separator?1:0)>MaxStemBytes)break;
    if(separator){out[used++]='_';separator=false;}
    out[used++]=mapped[0];if(count==2)out[used++]=mapped[1];
  }
  if(!used){out[used++]='S';out[used++]='i';out[used++]='g';out[used++]='n';out[used++]='a';out[used++]='l';}
  out[used]=0;
}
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
inline uint64_t fileBytes2(uint16_t nameBytes,uint32_t summaryBytes,uint32_t pulses,uint32_t blocks){return uint64_t(HeaderBytes2)+nameBytes+summaryBytes+uint64_t(pulses)*PulseBytes+uint64_t(blocks)*BlockBytes+CrcBytes;}
struct SummaryRecord {
  uint32_t preambleBits=0,bits=0,count=0,endCount=0,pauseBeforeMin=0,pauseBeforeMax=0,pauseAfterMin=0,pauseAfterMax=0,cycleMin=0,cycleMax=0,cycleCount=0;
  const char* preambleHex=nullptr;size_t preambleHexLen=0;
  const char* hex=nullptr;size_t hexLen=0;
};
inline bool parseNumber(const char* p,size_t n,uint32_t& v){
  if(!n||n>10)return false;
  uint64_t x=0;for(size_t i=0;i<n;i++){if(p[i]<'0'||p[i]>'9')return false;x=x*10+(p[i]-'0');if(x>UINT32_MAX)return false;}v=(uint32_t)x;return true;
}
inline bool validHex(const char* p,size_t n,uint32_t bits){
  if(!bits)return n==1&&p[0]=='-';
  if(n!=(bits+3)/4)return false;
  unsigned last=0;
  for(size_t i=0;i<n;i++){const char c=p[i];if(c>='0'&&c<='9')last=c-'0';else if(c>='A'&&c<='F')last=c-'A'+10;else return false;}
  const unsigned padding=(4-bits%4)%4;return !(last&((1U<<padding)-1));
}
// A row is a diagnostic observation, not a validated message or TX instruction.
inline bool parseSummaryRow(const char* p,size_t n,SummaryRecord& r){
  const char* part[13];size_t len[13];size_t start=0,fields=0;
  for(size_t i=0;i<=n;i++)if(i==n||p[i]==','){
    if(fields==13||i==start)return false;
    part[fields]=p+start;len[fields++]=i-start;start=i+1;
  }
  if(fields!=13)return false;
  uint32_t* nums[]={&r.preambleBits,&r.bits,&r.count,&r.endCount,&r.pauseBeforeMin,&r.pauseBeforeMax,&r.pauseAfterMin,&r.pauseAfterMax,&r.cycleMin,&r.cycleMax,&r.cycleCount};
  const unsigned idx[]={0,2,4,5,6,7,8,9,10,11,12};
  for(unsigned i=0;i<11;i++)if(!parseNumber(part[idx[i]],len[idx[i]],*nums[i]))return false;
  r.preambleHex=part[1];r.preambleHexLen=len[1];r.hex=part[3];r.hexLen=len[3];
  if(r.preambleBits>2048||r.bits<16||r.bits>2048||!r.count||r.endCount>r.count||r.cycleCount>r.endCount)return false;
  if(!validHex(r.preambleHex,r.preambleHexLen,r.preambleBits)||!validHex(r.hex,r.hexLen,r.bits))return false;
  if(r.pauseBeforeMin>r.pauseBeforeMax||r.pauseAfterMin>r.pauseAfterMax||r.cycleMin>r.cycleMax)return false;
  if(bool(r.preambleBits)!=bool(r.pauseBeforeMin)||bool(r.pauseBeforeMin)!=bool(r.pauseBeforeMax)||bool(r.endCount)!=bool(r.pauseAfterMin)||bool(r.pauseAfterMin)!=bool(r.pauseAfterMax)||bool(r.cycleCount)!=bool(r.cycleMin)||bool(r.cycleMin)!=bool(r.cycleMax))return false;
  return true;
}
inline bool validateSummary(const char* p,size_t n,uint32_t observedPulses,uint32_t& rows){
  rows=0;if(n>MaxSummaryBytes)return false;
  uint64_t count=0;size_t start=0;
  while(start<n){
    size_t end=start;while(end<n&&p[end]!='\n')end++;
    SummaryRecord r;if(!parseSummaryRow(p+start,end-start,r)||++rows>MaxSummaryRows)return false;
    count+=r.count;if(count>observedPulses)return false;
    start=end+1;
  }
  return true;
}
inline void pulse(uint8_t* p,uint32_t time,uint32_t duration,bool high,bool start){put32(p,time);put32(p+4,duration);p[8]=(high?1:0)|(start?2:0);}
inline void block(uint8_t* p,uint64_t time,uint32_t first,uint32_t count,uint32_t duration,uint32_t batch){put64(p,time);put32(p+8,first);put32(p+12,count);put32(p+16,duration);put32(p+20,batch);}
}


