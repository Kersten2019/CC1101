#include "logger.h"
namespace Logger {
namespace {
constexpr unsigned CAPACITY=100, WIDTH=192;
char lines[CAPACITY][WIDTH];
unsigned next=0, count=0;
uint32_t rev=0;
}
void write(const char* level,const String& message){
  snprintf(lines[next],WIDTH,"[%10lu ms] [%-5s] %s",(unsigned long)millis(),level,message.c_str());
  Serial.println(lines[next]);
  next=(next+1)%CAPACITY;
  if(count<CAPACITY)++count;
  ++rev;
}
void clear(){next=0;count=0;memset(lines,0,sizeof(lines));++rev;}
uint32_t revision(){return rev;}
String snapshot(){
  String out;
  if(!out.reserve(count*WIDTH+1))return "Not enough memory";
  for(unsigned i=0;i<count;++i){out+=lines[(next+CAPACITY-count+i)%CAPACITY];out+='\n';}
  return out;
}
}
