#pragma once
#include <stdint.h>
namespace Sniffer {
constexpr uint32_t BufferBytes=2U*1024U*1024U;
struct State { bool running; uint32_t count, dropped, overwritten, lastUs; int error; uint32_t edgeErrors; bool rmt; uint32_t blocks, emptyBlocks, minBlock, maxBlock, shortPulses; uint64_t wallUs, capturedUs; };
struct Pulse { uint32_t us; uint32_t duration; bool high; bool blockStart; };
constexpr uint32_t Capacity=BufferBytes/sizeof(Pulse);
bool start();
void toggleBackend();
void stop();
void tick();
State state();
bool pulse(uint32_t index, Pulse& out);
}
