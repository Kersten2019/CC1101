#pragma once
#include <Arduino.h>
#include <FS.h>
#include "sniffer.h"
namespace RfsStore {
struct Analysis {uint32_t bitTenths;uint16_t gapSymbols;uint8_t tolerance,preambleBits;};
bool validName(const String& name);
// Read metadata only; full integrity is checked when saving/reading the body.
struct Metadata {String name;uint16_t version;bool hasRaw;uint32_t summaryBytes,observedPulses,observedBlocks,frequencyHz,bitTenths;bool ook;};
bool readMetadata(fs::File& file,Metadata& meta);
bool readName(fs::File& file,String& name);
bool readSummary(const String& filename,Metadata& meta,String& summary,String& error);
bool save(const String& id,const String& name,const Analysis& analysis,const Sniffer::State& raw,const String& summary,bool includeRaw,String& filename,String& error);
bool renameFromDisplayName(const String& current,String& filename,String& error);
}


