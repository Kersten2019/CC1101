#pragma once
#include "rfs_format.h"
namespace SignalCatalogStats {
constexpr size_t CacheCapacity=256*1024;
struct Stats {uint32_t rows=0,observations=0,bounded=0;};
// "Bounded" means observed preamble and trailing pause, not valid protocol data.
inline bool analyze(const char* p,size_t n,uint32_t observedPulses,Stats& out){
  out=Stats{};
  if(n>RfsFormat::MaxSummaryBytes)return false;
  size_t start=0;
  while(start<n){
    size_t end=start;while(end<n&&p[end]!='\n')++end;
    RfsFormat::SummaryRecord r;
    if(!RfsFormat::parseSummaryRow(p+start,end-start,r)||out.rows>=RfsFormat::MaxSummaryRows||
       r.count>observedPulses-out.observations)return false;
    ++out.rows;out.observations+=r.count;
    if(r.preambleBits)out.bounded+=r.endCount;
    start=end+1;
  }
  return true;
}
inline bool fits(size_t used,size_t bytes){
  return used<CacheCapacity&&bytes<CacheCapacity-used;
}
inline bool groupAt(const char* p,size_t n,unsigned index,RfsFormat::SummaryRecord& out){
  size_t start=0;
  while(start<n){
    size_t end=start;while(end<n&&p[end]!='\n')++end;
    if(index==0)return RfsFormat::parseSummaryRow(p+start,end-start,out);
    --index;start=end+1;
  }
  return false;
}
}
