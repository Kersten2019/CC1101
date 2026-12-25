#include "signal_catalog.h"
#include "rfs_store.h"
#include "logger.h"
#include <LittleFS.h>
#include <algorithm>
#include <cstring>
namespace SignalCatalog {
namespace {
Entry entries[Capacity];
int used=0;uint32_t skipped=0,bad=0;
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
const Entry* entry(int index){return index>=0&&index<used?&entries[index]:nullptr;}
bool refreshIfDirty(bool fsOK){
  if(!dirty)return false;
  dirty=false;used=0;skipped=bad=0;ready=false;
  if(!fsOK)return true;
  File dir=LittleFS.open("/signals");
  if(!dir||!dir.isDirectory()){Logger::write("WARN","RFS-Verzeichnis nicht verfuegbar");return true;}
  ready=true;
  for(File f=dir.openNextFile();f;f=dir.openNextFile()){
    String filename=f.name();int slash=filename.lastIndexOf('/');if(slash>=0)filename=filename.substring(slash+1);
    if(!f.isDirectory()&&filename.endsWith(".rfs")){
      RfsStore::Metadata meta;
      if(!validFilename(filename)||!RfsStore::readMetadata(f,meta))bad++;
      else if(used>=int(Capacity))skipped++;
      else {
        Entry& e=entries[used++];memset(&e,0,sizeof(e));
        strncpy(e.name,meta.name.c_str(),sizeof(e.name)-1);strncpy(e.filename,filename.c_str(),sizeof(e.filename)-1);
        e.frequencyHz=meta.frequencyHz;e.observedPulses=meta.observedPulses;e.summaryBytes=meta.summaryBytes;e.bitTenths=meta.bitTenths;
        e.version=meta.version;e.hasRaw=meta.hasRaw;e.ook=meta.ook;
      }
    }
    f.close();delay(1);
  }
  dir.close();
  std::sort(entries,entries+used,[](const Entry& a,const Entry& b){int cmp=strcmp(a.name,b.name);return cmp?cmp<0:strcmp(a.filename,b.filename)<0;});
  Logger::write("INFO","RFS-Verzeichnis: "+String(used)+" Dateien; ungueltig="+String(bad)+"; Limit="+String(skipped));
  return true;
}
}
