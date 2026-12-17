#pragma once
#include <stdint.h>
namespace Sniffer {
struct State { bool running; uint32_t count, dropped, overwritten, lastUs; int error; };
struct Pulse { uint32_t us; uint32_t duration; bool high; };
bool start();
void stop();
void tick();
State state();
bool pulse(uint32_t index, Pulse& out);
}
