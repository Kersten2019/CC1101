#pragma once
#include <stdint.h>
#include <stddef.h>
namespace SignalCatalog {
constexpr size_t Capacity=128;
struct Entry {
  char name[65], filename[49];
  uint32_t frequencyHz, observedPulses, summaryBytes, bitTenths;
  uint32_t summaryOffset, groupCount, observationCount, boundedCount, observedBlocks;
  uint16_t version;
  bool hasRaw, ook, summaryCached;
};
// All operations run in the Arduino main loop, not the RF worker.
void invalidate();
bool refreshIfDirty(bool fsOK);
int count();
uint32_t omitted();
uint32_t invalid();
bool available();
const Entry* entry(int index);
struct Group {uint32_t bits,preambleBits,count,boundedCount,cycles;};
bool group(int index,unsigned groupIndex,Group& out);
size_t cacheBytes();
uint32_t uncached();
// Pointer valid until next invalidation/refresh; never exposes RAW data.
const char* cachedSummary(const Entry& e);
const Entry* find(const char* filename);
}
