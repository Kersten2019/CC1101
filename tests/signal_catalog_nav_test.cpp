#include "signal_catalog_nav.h"
#include <cassert>
int main(){using namespace SignalCatalogNav;
  assert(move(0,20,0)==0);assert(firstVisible(0,0)==0);
  assert(move(0,-1,4)==0);assert(move(3,10,4)==4);
  assert(firstVisible(4,4)==0);assert(firstVisible(4,9)==0);assert(firstVisible(5,9)==1);
  assert(firstVisible(9,9)==5);assert(move(9,-1,9)==8);
  assert(move(0,1000,128)==128);assert(firstVisible(128,128)==124);
}
