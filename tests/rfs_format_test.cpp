#include "rfs_format.h"
#include <cassert>
#include <cstring>
int main(){using namespace RfsFormat;
  uint8_t b[24]={};pulse(b,0x12345678,400,true,true);assert(get32(b)==0x12345678);assert(get32(b+4)==400);assert(b[8]==3);
  block(b,0x100000001ULL,3,7,800,2);assert(get32(b)==1&&get32(b+4)==1&&get32(b+8)==3&&get32(b+20)==2);
  assert((crc32(0xffffffffU,(const uint8_t*)"123456789",9)^0xffffffffU)==0xcbf43926U);
  assert(fileBytes(10,20,2)==96+10+180+48+4);
  char stem[MaxStemBytes+1];
  filenameStem("Garage",stem);assert(!strcmp(stem,"Garage"));
  filenameStem("Tor oben",stem);assert(!strcmp(stem,"Tor_oben"));
  filenameStem("Tür / außen",stem);assert(!strcmp(stem,"Tuer_aussen"));
  filenameStem("../../",stem);assert(!strcmp(stem,"Signal"));
  filenameStem("A---B  C",stem);assert(!strcmp(stem,"A_B_C"));
  filenameStem("abcdefghijklmnopqrstuvwxyz0123456789",stem);assert(strlen(stem)<=MaxStemBytes);
}

