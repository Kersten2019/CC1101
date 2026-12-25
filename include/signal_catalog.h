#pragma once
#include <stdint.h>
#include <stddef.h>
namespace SignalCatalog {
constexpr size_t Capacity=128;
struct Entry {
  char name[65], filename[49];
  uint32_t frequencyHz, observedPulses, summaryBytes, bitTenths;
  uint16_t version;
  bool hasRaw, ook;
};
// All operations run in the Arduino main loop, not the RF worker.
void invalidate();
bool refreshIfDirty(bool fsOK);
int count();
uint32_t omitted();
uint32_t invalid();
bool available();
const Entry* entry(int index);
}
