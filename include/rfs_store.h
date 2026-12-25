#pragma once
#include <Arduino.h>
#include <FS.h>
#include "sniffer.h"
namespace RfsStore {
struct Analysis {uint32_t bitTenths;uint16_t gapSymbols;uint8_t tolerance,preambleBits;};
bool validName(const String& name);
// Read metadata only; full integrity is checked when saving/reading the body.
bool readName(fs::File& file,String& name);
bool save(const String& id,const String& name,const Analysis& analysis,const Sniffer::State& raw,String& filename,String& error);
bool renameFromDisplayName(const String& current,String& filename,String& error);
}

