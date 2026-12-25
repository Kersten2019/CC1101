#include "signal_catalog.h"
#include "rfs_store.h"
#include "logger.h"
#include "signal_catalog_stats.h"
#include <esp_heap_caps.h>
#include <LittleFS.h>
#include <algorithm>
#include <cstring>
namespace SignalCatalog {
namespace {
Entry entries[Capacity];
int used=0;uint32_t skipped=0,bad=0,notCached=0;
char* cache=nullptr;
size_t cacheUsed=0;
bool cacheAttempted=false;
bool dirty=true,ready=false;
bool validFilename(const String& n){
  if(n.length()>48||!n.endsWith(".rfs"))return false;
  for(unsigned i=0;i<n.length();i++){
    const unsigned char c=n[i];
    if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))return false;
  }
  return true;
}
}
void invalidate(){dirty=true;}
int count(){return used;}
uint32_t omitted(){return skipped;}
uint32_t invalid(){return bad;}
bool available(){return ready;}
size_t cacheBytes(){return cacheUsed;}
uint32_t uncached(){return notCached;}
const Entry* entry(int index){return index>=0&&index<used?&entries[index]:nullptr;}
const Entry* find(const char* filename){
  if(dirty)return nullptr;
  for(int i=0;i<used;i++)if(!strcmp(entries[i].filename,filename))return &entries[i];
  return nullptr;
}
const char* cachedSummary(const Entry& e){
  if(dirty||!e.summaryCached)return nullptr;
  if(!e.summaryBytes)return "";
  if(!cache||e.summaryOffset>=cacheUsed||e.summaryBytes>=cacheUsed-e.summaryOffset)return nullptr;
  return cache+e.summaryOffset;
}
bool group(int index,unsigned groupIndex,Group& out){
  const auto* e=entry(index);if(!e)return false;
  const char* p=cachedSummary(*e);if(!p)return false;
  RfsFormat::SummaryRecord r;
  if(!SignalCatalogStats::groupAt(p,e->summaryBytes,groupIndex,r))return false;
  out={r.bits,r.preambleBits,r.count,r.preambleBits?r.endCount:0,r.cycleCount};return true;
}
bool refreshIfDirty(bool fsOK){
  if(!dirty)return false;
  dirty=false;used=0;skipped=bad=notCached=0;cacheUsed=0;ready=false;
  cacheAttempted=cache!=nullptr;
  if(!fsOK)return true;
  File dir=LittleFS.open("/signals");
  if(!dir||!dir.isDirectory()){Logger::write("WARN","RFS-Verzeichnis nicht verfuegbar");return true;}
  ready=true;
  for(File f=dir.openNextFile();f;f=dir.openNextFile()){
    String filename=f.name();int slash=filename.lastIndexOf('/');if(slash>=0)filename=filename.substring(slash+1);
    if(!f.isDirectory()&&filename.endsWith(".rfs")){
      if(!validFilename(filename))++bad;
      else if(used>=int(Capacity))++skipped;
      else {
        f.close(); // Free handle before complete CRC read.
        RfsStore::Metadata meta;String summary,error;SignalCatalogStats::Stats stats;
        if(!RfsStore::readSummary(filename,meta,summary,error)||
           !SignalCatalogStats::analyze(summary.c_str(),summary.length(),meta.observedPulses,stats)){
          ++bad;Logger::write("WARN","RFS nicht aufgenommen: "+filename+"; "+error);
        }else{
          Entry& e=entries[used++];memset(&e,0,sizeof(e));
          strncpy(e.name,meta.name.c_str(),sizeof(e.name)-1);strncpy(e.filename,filename.c_str(),sizeof(e.filename)-1);
          e.frequencyHz=meta.frequencyHz;e.observedPulses=meta.observedPulses;e.observedBlocks=meta.observedBlocks;e.summaryBytes=meta.summaryBytes;e.bitTenths=meta.bitTenths;
          e.version=meta.version;e.hasRaw=meta.hasRaw;e.ook=meta.ook;
          e.groupCount=stats.rows;e.observationCount=stats.observations;e.boundedCount=stats.bounded;
          if(!e.summaryBytes)e.summaryCached=true;
          else{
            if(!cacheAttempted){
              cacheAttempted=true;
              cache=(char*)heap_caps_malloc(SignalCatalogStats::CacheCapacity,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
            }
            if(cache&&SignalCatalogStats::fits(cacheUsed,e.summaryBytes)){
              e.summaryOffset=cacheUsed;
              memcpy(cache+cacheUsed,summary.c_str(),e.summaryBytes+1);
              cacheUsed+=e.summaryBytes+1;e.summaryCached=true;
            }else ++notCached;
          }
        }
      }
    }
    f.close();delay(1);
  }
  dir.close();
  std::sort(entries,entries+used,[](const Entry& a,const Entry& b){int cmp=strcmp(a.name,b.name);return cmp?cmp<0:strcmp(a.filename,b.filename)<0;});
  Logger::write("INFO","RFS-Verzeichnis: "+String(used)+" CRC-geprueft; ungueltig="+String(bad)+"; Limit="+String(skipped)+"; Analyse-RAM="+String(cacheUsed)+" B; ohne Cache="+String(notCached));
  return true;
}
}
