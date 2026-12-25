#pragma once
#include <stdint.h>
namespace SignalCatalogNav {
constexpr int VisibleRows=5;
// The last row is always Back, including an empty catalogue.
inline int move(int selected,int64_t delta,int entries){
  int64_t next=int64_t(selected)+delta;
  return next<0?0:next>entries?entries:int(next);
}
inline int firstVisible(int selected,int entries){
  const int maxFirst=entries+1>VisibleRows?entries+1-VisibleRows:0;
  const int first=selected-VisibleRows+1;
  return first<0?0:first>maxFirst?maxFirst:first;
}
}
