#include "signal_catalog_stats.h"
#include <cassert>
#include <cstring>
int main(){
  using namespace SignalCatalogStats;
  const char* s="15,AAAA,21,9BA338,3,2,4400,4420,6380,6400,25200,25220,1\n0,-,16,ABCD,2,1,0,0,6400,6400,0,0,0";
  Stats stats;
  assert(analyze(s,strlen(s),5,stats));
  assert(stats.rows==2&&stats.observations==5&&stats.bounded==2);
  assert(!analyze(s,strlen(s),4,stats));
  assert(analyze("",0,0,stats)&&stats.rows==0);
  assert(!analyze("garbage",7,10,stats));
  RfsFormat::SummaryRecord r;
  assert(groupAt(s,strlen(s),0,r)&&r.bits==21&&r.preambleBits==15&&r.count==3);
  assert(groupAt(s,strlen(s),1,r)&&r.bits==16&&r.preambleBits==0);
  assert(!groupAt(s,strlen(s),2,r));
  assert(fits(0,CacheCapacity-1));
  assert(!fits(0,CacheCapacity));
  assert(!fits(CacheCapacity,0));
  assert(fits(CacheCapacity-2,1));
}
