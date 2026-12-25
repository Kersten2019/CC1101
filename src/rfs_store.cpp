#include "rfs_store.h"
#include "rfs_format.h"
#include <LittleFS.h>
#include <cstring>
#include <ctype.h>
namespace RfsStore {
namespace {
using namespace RfsFormat;
constexpr char TempPath[]="/rfs-write.tmp";
String uniqueFilename(const String& name,const String& current=String()){
  char stem[MaxStemBytes+1];filenameStem(name.c_str(),stem);
  for(unsigned i=1;i<=9999;i++){
    String candidate=String(stem)+(i==1?String():String("_")+String(i))+".rfs";
    if(candidate==current||!LittleFS.exists("/signals/"+candidate))return candidate;
  }
  return String();
}
class Writer {
  fs::File& file;
  uint8_t buf[1024];size_t used=0;uint32_t crc=0xffffffffU;
 public:
  explicit Writer(fs::File& f):file(f){}
  bool flush(){if(!used)return true;if(file.write(buf,used)!=used)return false;used=0;delay(1);return true;}
  bool write(const uint8_t* p,size_t n,bool checksum=true){
    if(checksum)crc=crc32(crc,p,n);
    while(n){size_t take=n<sizeof(buf)-used?n:sizeof(buf)-used;memcpy(buf+used,p,take);used+=take;p+=take;n-=take;if(used==sizeof(buf)&&!flush())return false;}
    return true;
  }
  bool finish(){uint8_t value[4];put32(value,crc^0xffffffffU);return write(value,sizeof(value),false)&&flush();}
};
bool verify(const char* path,uint64_t size){
  fs::File f=LittleFS.open(path,"r");if(!f||f.size()!=size||size<CrcBytes)return false;
  uint8_t buf[1024];uint32_t crc=0xffffffffU;uint64_t left=size-CrcBytes;
  while(left){size_t n=left<sizeof(buf)?size_t(left):sizeof(buf);if(f.read(buf,n)!=n)return false;crc=crc32(crc,buf,n);left-=n;delay(1);}
  return f.read(buf,CrcBytes)==CrcBytes&&get32(buf)==(crc^0xffffffffU);
}
}
bool validName(const String& name){
  if(!name.length()||name.length()>RfsFormat::MaxNameBytes)return false;
  for(unsigned i=0;i<name.length();i++){const uint8_t ch=name[i];if(ch<32||ch==127)return false;}
  return true;
}
bool readName(fs::File& file,String& name){
  using namespace RfsFormat;
  uint8_t h[HeaderBytes];if(!file.seek(0)||file.read(h,sizeof(h))!=sizeof(h)||memcmp(h,"RFS1",4)||get16(h+4)!=Version)return false;
  const uint16_t len=get16(h+78);if(!len||len>MaxNameBytes||get16(h+6)!=HeaderBytes+len||file.size()!=fileBytes(len,get32(h+16),get32(h+20)))return false;
  char n[MaxNameBytes+1];if(file.read((uint8_t*)n,len)!=len)return false;n[len]=0;
  name=String(n);return name.length()==len&&validName(name);
}
bool save(const String& id,const String& name,const Analysis& analysis,const Sniffer::State& raw,String& filename,String& error){
  using namespace RfsFormat;
  if(!validName(name)||id.length()!=16||!raw.count||raw.running){error="Ungueltige Aufnahme oder Name";return false;}
  for(unsigned i=0;i<id.length();i++)if(!isxdigit((unsigned char)id[i])){error="Ungueltige ID";return false;}
  filename=uniqueFilename(name);
  if(!filename.length()){error="Kein freier Dateiname";return false;}
  const String path="/signals/"+filename;
  if(LittleFS.exists(TempPath)&&!LittleFS.remove(TempPath)){error="Temporaere Datei nicht entfernbar";return false;}
  const uint64_t bytes=fileBytes(name.length(),raw.count,raw.blockRecords);
  const size_t total=LittleFS.totalBytes(), used=LittleFS.usedBytes();
  if(used>total||bytes+8192>uint64_t(total-used)){error="Nicht genug freier LittleFS-Speicher";return false;}
  fs::File file=LittleFS.open(TempPath,"w");if(!file){error="Datei konnte nicht angelegt werden";return false;}
  uint8_t h[HeaderBytes]={};memcpy(h,"RFS1",4);put16(h+4,Version);put16(h+6,HeaderBytes+name.length());
  put32(h+8,raw.captureId);put32(h+12,raw.frequencyHz);put32(h+16,raw.count);put32(h+20,raw.blockRecords);
  put32(h+24,raw.dropped);put32(h+28,raw.edgeErrors);put32(h+32,raw.overwritten);put32(h+36,raw.blockRecordDrops);
  put32(h+40,raw.idleUs);put32(h+44,raw.filterUs);put32(h+48,(uint32_t)raw.error);put64(h+52,raw.wallUs);put64(h+60,raw.capturedUs);
  put32(h+68,analysis.bitTenths);put16(h+72,analysis.gapSymbols);h[74]=analysis.tolerance;h[75]=analysis.preambleBits;
  h[76]=raw.rmt?1:0;h[77]=raw.ook?1:0;put16(h+78,name.length());memcpy(h+80,id.c_str(),16);
  Writer writer(file);bool ok=writer.write(h,sizeof(h))&&writer.write((const uint8_t*)name.c_str(),name.length());
  for(uint32_t i=0;ok&&i<raw.count;i++){
    Sniffer::Pulse p;if(!Sniffer::pulse(i,p)){ok=false;break;}
    uint8_t b[PulseBytes];pulse(b,p.us,p.duration,p.high,p.blockStart);ok=writer.write(b,sizeof(b));
  }
  for(uint32_t i=0;ok&&i<raw.blockRecords;i++){
    Sniffer::Block b;if(!Sniffer::block(i,b)){ok=false;break;}
    uint8_t v[BlockBytes];block(v,b.readUs,b.firstPulse,b.pulseCount,b.durationUs,b.batchIndex);ok=writer.write(v,sizeof(v));
  }
  if(ok)ok=writer.finish();file.flush();file.close();
  if(ok)ok=verify(TempPath,bytes);
  if(ok&&!LittleFS.exists(path)&&LittleFS.rename(TempPath,path.c_str()))return true;
  LittleFS.remove(TempPath);error="Speichern oder CRC-Pruefung fehlgeschlagen";return false;
}
bool renameFromDisplayName(const String& current,String& filename,String& error){
  if(!current.endsWith(".rfs")||current.length()>48){error="Ungueltige Datei";return false;}
  for(unsigned i=0;i<current.length();i++){
    const unsigned char c=current[i];if(!isalnum(c)&&c!='_'&&c!='-'&&c!='.'){error="Ungueltige Datei";return false;}
  }
  const String path="/signals/"+current;
  fs::File f=LittleFS.open(path,"r");String name;
  if(!f||!readName(f,name)){error="Keine gueltige RFS-Datei";return false;}
  const uint64_t size=f.size();f.close();
  if(!verify(path.c_str(),size)){error="CRC-Pruefung fehlgeschlagen";return false;}
  filename=uniqueFilename(name,current);
  if(!filename.length()){error="Kein freier Dateiname";return false;}
  if(filename==current)return true;
  const String target="/signals/"+filename;
  if(LittleFS.exists(target)||!LittleFS.rename(path.c_str(),target.c_str())){error="Umbenennen fehlgeschlagen";return false;}
  return true;
}
}

