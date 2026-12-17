#include "logger.h"
#include "sync.h"
namespace Logger {
namespace {
constexpr unsigned CAPACITY=100, WIDTH=192;
char lines[CAPACITY][WIDTH];
unsigned next=0, count=0;
uint32_t rev=0, serialRev=0;
}
void write(const char* level,const String& message){
  Sync::Guard lock(Sync::log);
  snprintf(lines[next],WIDTH,"[%10lu ms] [%-5s] %s",(unsigned long)millis(),level,message.c_str());
  next=(next+1)%CAPACITY;
  if(count<CAPACITY)++count;
  ++rev;
}
void clear(){Sync::Guard lock(Sync::log);next=0;count=0;memset(lines,0,sizeof(lines));++rev;serialRev=rev;}
uint32_t revision(){Sync::Guard lock(Sync::log);return rev;}
void flushSerial(){
  for(int n=0;n<8;n++){
    char line[WIDTH];
    {
      Sync::Guard lock(Sync::log);
      if(serialRev==rev)return;
      if(rev-serialRev>count)serialRev=rev-count;
      if(serialRev==rev)return;
      unsigned i=(next+CAPACITY-(rev-serialRev))%CAPACITY;
      memcpy(line,lines[i],WIDTH);++serialRev;
    }
    Serial.println(line);
  }
}
String snapshot(){Sync::Guard lock(Sync::log);
  String out;
  if(!out.reserve(count*WIDTH+1))return "Not enough memory";
  for(unsigned i=0;i<count;++i){out+=lines[(next+CAPACITY-count+i)%CAPACITY];out+='\n';}
  return out;
}
}
