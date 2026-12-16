#pragma once
namespace Display {
void begin();
void render(const char* version,int page,int selected,int firstVisible,bool fsOK,int radioStatus);
constexpr int MenuCount=8, VisibleRows=6;
}
