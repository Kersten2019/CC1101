#include "tx_timing_test.h"
#include <cassert>
int main(){
  using namespace TxTimingTest;
  assert(eligible(433920000,true,4000));
  assert(!eligible(433920000,false,4000));
  assert(!eligible(868000000,true,4000));
  assert(!eligible(433920000,true,1999));
  assert(!eligible(433920000,true,10001));
  assert(symbolUs(4000)==400);
  assert(symbolUs(4060)==406);
  assert(symbolUs(3630)==363);
  assert(symbolUs(3995)==400);
  assert(symbolUs(0)==0);
  assert(Pairs==8 && Bursts==5 && GapMs==200 && PowerDbm==-10);
  assert(burstUs(400)==6400);
  assert(nominalTestUs(400)==832000);
  assert(nominalTestUs(1000)==880000);
  assert(ReferencePairs==14 && ReferenceItems==42);
  assert(ReferenceFrame[7].low==11 && ReferenceFrame[13].low==16);
  assert(referenceFrameUs()==25200);
  assert(ReferenceFrames==3 && ReferenceBursts==3);
  assert(referenceFrameUs()*ReferenceFrames==75600);
}
