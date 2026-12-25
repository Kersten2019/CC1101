#pragma once
namespace Display {
void begin();
void render(const char* version,int page,int selected,int firstVisible,bool fsOK,int radioStatus,int settingsRow=0,bool editing=false,int scannerRow=0,int profileDraft=-1,int remoteAction=2,int remoteTestResult=-99999);
void updateScanner();
void updateSpectrum(int row,int profileDraft=-1);
constexpr int RFPage=8, EncoderPage=9, SnifferConfigPage=10, RemoteDetailPage=11, DiagnosticsPage=12;
constexpr int DiagnosticsMenuIndex=8, MenuCount=9, VisibleRows=6;
}
