#include "sync.h"
namespace Sync {
SemaphoreHandle_t spi=nullptr,scan=nullptr,log=nullptr;
bool begin(){
 spi=xSemaphoreCreateRecursiveMutex();
 scan=xSemaphoreCreateRecursiveMutex();
 log=xSemaphoreCreateRecursiveMutex();
 return spi&&scan&&log;
}
}
