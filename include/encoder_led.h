#pragma once
namespace EncoderLED {
constexpr int ModeCount=12;
void begin();
void tick();
int mode();
int brightness();
const char* name();
void changeMode(int delta);
void changeBrightness(int delta);
void save();
}
