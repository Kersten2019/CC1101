#pragma once
#include <stdint.h>
namespace Scanner {
constexpr uint32_t StartHz=433050000, EndHz=434790000, StepHz=25000;
constexpr unsigned Count=(EndHz-StartHz+StepHz-1)/StepHz+1;
struct Profile { const char* name; uint32_t startHz,endHz; unsigned count; };
void begin();
const Profile& profile();
void nextProfile();
uint32_t frequency(unsigned i);
struct State {
  bool running=false, valid=false, peakValid=false;
  uint32_t frequency=StartHz, peakFrequency=0, sweeps=0;
  float rssi=0, peak=0;
  int error=0;
};
const State& state();
void start();
void stop();
void resetPeak();
void tick();
bool sample(unsigned index,float& value);
bool peakSample(unsigned index,float& value);
}
