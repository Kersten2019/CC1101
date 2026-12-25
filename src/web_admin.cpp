#include "web_admin.h"
#include "build_info.h"
#include "logger.h"
#include "scanner.h"
#include "sniffer.h"
#include "raw_analysis_page.h"
#include "rfs_store.h"
#include "signal_catalog.h"
#include "rfs_format.h"
#include <Preferences.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <Update.h>
#include <esp_system.h>
#include "board_pins.h"

namespace WebAdmin {
WebServer web(80);
String token, ssid;
Preferences prefs;
DNSServer dns;
bool setupMode=false, prefsOK=false;
String savedSSID, savedPassword;
unsigned long lostSince=0;

static bool fsOK=false, wifiOK=false, uploadOK=false, otaOK=false;
static int radioStatus=-1;
static String VERSION;
File incoming;
String incomingPath;
unsigned long rebootAt=0;

String randomHex() {
  char b[17];
  snprintf(b,sizeof(b),"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());
  return b;
}
bool auth() {
  if(setupMode){web.send(403,"text/plain","Setup only");return false;}
  return true;
}
bool allowed() {
  return !setupMode && web.hasArg("token") && web.arg("token")==token;
}
bool validName(const String& n) {
  if(!n.length() || n.length()>48 || n=="." || n=="..") return false;
  for(unsigned i=0;i<n.length();++i) {
    char c=n[i];
    if(!isalnum((unsigned char)c) && c!='_' && c!='-' && c!='.') return false;
  }
  return true;
}
String filePath(const String& n) { return "/signals/"+n; }
bool unsignedArg(const char* key,uint32_t min,uint32_t max,uint32_t& result){
  const String v=web.arg(key);if(!v.length()||v.length()>10)return false;
  uint64_t n=0;for(unsigned i=0;i<v.length();i++){if(v[i]<'0'||v[i]>'9')return false;n=n*10+(v[i]-'0');if(n>max)return false;}
  if(n<min)return false;result=(uint32_t)n;return true;
}


String htmlEscape(const String& in) {
  String out;
  for(unsigned i=0;i<in.length();i++){
    switch(in[i]){
      case '&':out+="&amp;";break;case '<':out+="&lt;";break;
      case '>':out+="&gt;";break;case '"':out+="&quot;";break;
      case 39:out+="&#39;";break;default:out+=in[i];
    }
  }
  return out;
}
void startSetup(){
  Logger::write("INFO","WLAN Setup-Modus gestartet");
  MDNS.end();
  WiFi.disconnect(false,false);
  WiFi.mode(WIFI_AP_STA);
  wifiOK=WiFi.softAP(ssid.c_str());
  setupMode=true;
  if(wifiOK)dns.start(53,"*",WiFi.softAPIP());
}
bool connectStation(const String& name,const String& password){
  Logger::write("INFO","WLAN Verbindungsversuch");
  WiFi.begin(name.c_str(),password.c_str());
  unsigned long start=millis();
  while(WiFi.status()!=WL_CONNECTED && millis()-start<18000){delay(100);}
  bool ok=WiFi.status()==WL_CONNECTED;
  Logger::write(ok?"INFO":"WARN",ok?"WLAN verbunden: "+WiFi.localIP().toString():String("WLAN Verbindung fehlgeschlagen"));
  return ok;
}
void setupPortal(bool scan=false){
  String h="<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><title>T-Embedded CC1101 WLAN</title><link rel='icon' type='image/svg+xml' href='/favicon.svg'><style>body{background:#252525;color:#eee;font:16px sans-serif;max-width:440px;margin:20px auto;padding:16px}input,select,button{box-sizing:border-box;width:100%;padding:12px;margin:6px 0}button{background:#178844;color:white;border:0}</style><h1>T-Embedded CC1101</h1><h2>WLAN konfigurieren</h2><p>Offener Setup-AP. Nur in vertrauenswuerdiger Umgebung verwenden.</p><form method='post' action='/wifi/scan'><button type='submit'>Nach WLAN suchen</button></form><form method='post' action='/wifi/save'>";
  if(scan){
    h+="<label>Gefundene Netzwerke</label><select onchange='document.getElementById(&quot;ssid&quot;).value=this.value'><option value=''>Bitte waehlen</option>";
  int n=WiFi.scanNetworks(false,true);
  Logger::write(n>=0?"INFO":"WARN","WLAN Scan Ergebnis="+String(n));
  for(int i=0;i<n;i++){
    String name=WiFi.SSID(i);
    if(name.length())h+="<option value='"+htmlEscape(name)+"'>"+htmlEscape(name)+" ("+String(WiFi.RSSI(i))+" dBm)</option>";
  }
  WiFi.scanDelete();
  h+="</select>";
  if(n<=0)h+="<p>Keine Netzwerke gefunden. SSID manuell eingeben oder erneut suchen.</p>";
  }
  h+="<label>SSID (auch manuell)</label><input id='ssid' name='ssid' maxlength='32' required><label>WLAN-Passwort</label><input name='password' type='password' maxlength='64'><button>Speichern und verbinden</button></form>";
  web.sendHeader("Cache-Control","no-store");
  web.send(200,"text/html",h);
}
String pageHead(const String& title){
  return String(R"HTML(<!doctype html><html lang="de"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>T-Embedded CC1101</title><link rel="icon" type="image/svg+xml" href="/favicon.svg"><style>
:root{color-scheme:dark}*{box-sizing:border-box}body{margin:0;background:#11171d;color:#e5edf3;font:16px system-ui,sans-serif}main{max-width:640px;margin:auto;padding:20px}header{border-bottom:1px solid #33414a;padding-bottom:16px;margin-bottom:20px}header b{font-size:23px;color:#75e0b0}header a{display:block;margin-top:8px}.back{display:block;padding:13px 16px;margin:12px 0;background:#34434e;color:#fff;text-decoration:none;border-radius:8px;text-align:center;font-weight:600}progress{width:100%;height:16px;accent-color:#75e0b0}.filecard{border-top:1px solid #34434e;padding:14px 0;overflow-wrap:anywhere}.download{display:block;background:#198655;color:#fff;text-decoration:none;padding:12px;border-radius:8px;text-align:center;font-weight:600}.remove{background:#34434e}pre{white-space:pre-wrap;overflow-wrap:anywhere;font:13px monospace;line-height:1.6}h1{font-size:22px}h2{font-size:18px}p{line-height:1.5}section,.tile{display:block;background:#1c2630;border:1px solid #34434e;border-radius:12px;padding:18px;margin:12px 0}.tile{text-decoration:none;color:#edf5fa;font-size:18px;font-weight:600}.tile small{display:block;color:#aabac7;margin-top:6px;font-size:14px;font-weight:400}small{color:#75e0b0}a{color:#75e0b0}button,input{max-width:100%;padding:12px;margin:8px 0;border-radius:8px}button{background:#198655;color:white;border:0;width:100%;cursor:pointer}form{margin:8px 0}</style></head><body><main><header><b>T-Embedded CC1101</b></header><h1>)HTML")+htmlEscape(title)+"</h1>"+(title=="Uebersicht"?"":"<a class=\"back\" href=\"/\">&#8592; Zur&uuml;ck zum Hauptmen&uuml;</a>");
}
void sendPage(const String& body){
  web.sendHeader("Cache-Control","no-store");
  web.send(200,"text/html",body+(web.uri()=="/"?"":"<a class=\"back\" href=\"/\">&#8592; Zur&uuml;ck zum Hauptmen&uuml;</a>")+"</main></body></html>");
}
void setupWeb() {
  web.on("/wifi/scan",HTTP_POST,[]{
    if(!setupMode||web.client().localIP()!=WiFi.softAPIP()){web.send(403);return;}
    setupPortal(true);
  });
  web.on("/wifi/save",HTTP_POST,[]{
    if(!setupMode||!prefsOK||web.client().localIP()!=WiFi.softAPIP()){web.send(403,"text/plain","Setup nur ueber Setup-AP und mit NVS verfuegbar");return;}
    String name=web.arg("ssid"), password=web.arg("password");
    if(!name.length()||name.length()>32||password.length()>64){web.send(400);return;}
    if(!connectStation(name,password)){
      WiFi.disconnect(false,false);
      web.send(400,"text/html","Verbindung fehlgeschlagen. <a href='/'>Zurueck</a>");return;
    }
    // Store both values as one NVS blob to avoid partially updated credentials.
    String credentials=name+"\n"+password;
    if(prefs.putString("wifi",credentials)==0){web.send(500,"text/plain","NVS write failed");return;}
    savedSSID=name;savedPassword=password;
    if(fsOK){
      LittleFS.mkdir("/config");
      File f=LittleFS.open("/config/wifi.conf","w");
      if(f){f.println("hostname=cc1101");f.println("ssid="+name);f.println("credentials=NVS");f.close();}
    }
    web.send(200,"text/html","WLAN gespeichert. Verbinde dich mit deinem Heimnetz. IP: "+WiFi.localIP().toString()+" – cc1101.local");
    rebootAt=millis()+2000;
  });
  web.on("/favicon.svg",HTTP_GET,[]{web.sendHeader("Cache-Control","public, max-age=86400");web.send(200,"image/svg+xml",R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><rect x="2" y="2" width="60" height="60" rx="14" fill="#11171d" stroke="#75e0b0" stroke-width="3"/><g fill="none" stroke="#75e0b0" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"><path d="M25 25V10l8-5M20 25h24v30H20z"/><path d="M25 39l4-7 5 12 5-7"/><path d="M42 13q8 4 8 12M46 7q13 6 13 18"/></g><circle cx="32" cy="50" r="2" fill="#75e0b0"/></svg>)SVG");});
  web.on("/favicon.ico",HTTP_GET,[]{web.sendHeader("Location","/favicon.svg");web.send(302);});
  web.on("/generate_204",HTTP_GET,[]{web.sendHeader("Location","http://192.168.4.1/");web.send(setupMode?302:204);});
  web.onNotFound([](){
    if(setupMode){web.sendHeader("Location","http://192.168.4.1/");web.send(302);}
    else web.send(404);
  });
  web.on("/",HTTP_GET,[]{
    if(setupMode){if(web.client().localIP()!=WiFi.softAPIP()){web.send(403);return;}setupPortal();return;}
    if(!auth())return;
    String h=pageHead("Uebersicht");
    h+="<section><small>SYSTEM ONLINE</small><h2>Firmware "+htmlEscape(VERSION)+"</h2><p>IP: "+WiFi.localIP().toString()+"</p><p>CC1101: "+String(radioStatus==0?"OK":"Fehler")+" | LittleFS: "+String(fsOK?"OK":"Nicht bereit")+"</p></section>";
    h+="<a class='tile' href='/files'>LittleFS / Dateimanager<small>Speicher, Import und Export</small></a><a class='tile' href='/ota'>OTA Firmwareupdate<small>Neue Firmware installieren</small></a><a class='tile' href='/system'>Systeminformationen<small>WLAN, Funkchip und Speicher</small></a>";
    h+="<a class=\'tile\' href=\'/logs\'>Live-Konsole<small>Systemmeldungen und Diagnose</small></a>";
    h+="<a class=\'tile\' href=\'/raw-analysis\'>RAW-Auswertung<small>Präambel, Pausen, BIN und HEX</small></a>";
    sendPage(h);
  });
  web.on("/raw-analysis",HTTP_GET,[]{
    if(!auth())return;
    String h=pageHead("RAW-Auswertung");
    h+="<script>const rawSaveToken=\'"+token+"\';</script>";
    h+=RawAnalysisPage::Html;
    sendPage(h);
  });
  web.on("/raw-analysis/save",HTTP_POST,[]{
    if(!allowed()){web.send(403,"text/plain","Nicht erlaubt");return;}
    if(!fsOK){web.send(503,"text/plain","LittleFS nicht bereit");return;}
    const auto raw=Sniffer::state();
    if(raw.running||Scanner::state().running){web.send(409,"text/plain","Bitte Funkaufnahme zuerst stoppen");return;}
    if(!raw.count){web.send(404,"text/plain","Keine RAW-Messwerte vorhanden");return;}
    uint32_t capture,bit,gap,tolerance,preamble;
    if(!unsignedArg("capture",1,UINT32_MAX,capture)||capture!=raw.captureId){web.send(409,"text/plain","Aufnahme geaendert. RAW-Daten erneut laden");return;}
    if(!unsignedArg("bitTenths",100,20000,bit)||!unsignedArg("gapSymbols",3,100,gap)||!unsignedArg("tolerance",5,49,tolerance)||!unsignedArg("preambleBits",12,128,preamble)){web.send(400,"text/plain","Ungueltige Analyseparameter");return;}
    String name=web.arg("name");name.trim();
    if(!RfsStore::validName(name)){web.send(400,"text/plain","Ungueltiger Name (max. 64 UTF-8-Bytes)");return;}
    uint32_t includeRaw;
    if(!unsignedArg("includeRaw",0,1,includeRaw)||!web.hasArg("summary")){web.send(400,"text/plain","Speicheroption fehlt");return;}
    const String summary=web.arg("summary");uint32_t rows=0;
    if(!RfsFormat::validateSummary(summary.c_str(),summary.length(),raw.count,rows)||(!includeRaw&&!rows)){web.send(400,"text/plain","Ungueltige oder fehlende Analysedaten");return;}
    const String id=randomHex();String filename,error;
    const RfsStore::Analysis config{bit,(uint16_t)gap,(uint8_t)tolerance,(uint8_t)preamble};
    if(!RfsStore::save(id,name,config,raw,summary,includeRaw!=0,filename,error)){Logger::write("ERROR","RFS Speichern: "+error);web.send(500,"text/plain; charset=utf-8",error);return;}
    SignalCatalog::invalidate();
    Logger::write("INFO","RFS gespeichert: "+filename+"; Analysegruppen="+String(rows)+"; RAW="+String(includeRaw?"ja":"nein"));
    web.sendHeader("Cache-Control","no-store");web.send(200,"text/plain; charset=utf-8","Gespeichert und CRC geprüft: "+name+" ("+filename+")");
  });
  web.on("/logs",HTTP_GET,[]{
    if(!auth())return;
    String h=pageHead("Live-Konsole");
    h+="<script>const clearToken=\'"+token+"\';</script>";
    h+=R"HTML(<section><p id="logstatus">Live-Aktualisierung alle 500 ms</p><pre id="log" style="background:#101820;padding:12px;max-height:420px;overflow:auto" aria-live="off"></pre><button id="pause">Pause</button><button id="clear" class="remove">Log löschen</button><a class="download" href="/logs/download">Log herunterladen</a></section><section><h2>RF-Messdaten</h2><p id="rfstats">Messstatistik wird geladen …</p><a class="download" href="/logs/rf.csv">RSSI CSV herunterladen</a><h2>RAW-Sniffer</h2><p id="rawstats">Messstatistik wird geladen …</p><a class="download" href="/logs/raw.csv">RAW CSV herunterladen</a><a class="back" href="/raw-analysis">RAW-Auswertung (BIN / HEX)</a><a class="download" href="/logs/raw_blocks.csv">RMT Block-CSV herunterladen</a><p>Blockzeit: Abholzeit im Hauptloop, kein Hardware-Zeitstempel. Idle-Modell und Lücken sind Schätzwerte.</p><p>Vor dem Download die Aufnahme stoppen. Neue Aufnahme oder Neustart verwirft die jeweiligen RAM-Daten.</p></section><script>
let paused=false,busy=false,clearing=false,generation=0,revision='';
const log=document.getElementById('log'), status=document.getElementById('logstatus'), button=document.getElementById('pause');
async function refresh(){if(paused||busy||clearing)return;busy=true;const epoch=generation;try{const r=await fetch('/logs/data?rev='+encodeURIComponent(revision),{cache:'no-store'});if(r.status===204)return;if(!r.ok)throw Error();const text=await r.text();if(!paused&&epoch===generation){const follow=log.scrollHeight-log.scrollTop-log.clientHeight<30;revision=r.headers.get('X-Log-Revision')||'';log.textContent=text;if(follow)log.scrollTop=log.scrollHeight;status.textContent='Live - Aktualisierung alle 500 ms';}}catch(e){if(!paused)status.textContent='Verbindung unterbrochen';}finally{busy=false;}}
button.onclick=()=>{paused=!paused;button.textContent=paused?'Fortsetzen':'Pause';status.textContent=paused?'Pausiert':'Live';if(!paused)refresh();};
const clearButton=document.getElementById('clear');
clearButton.onclick=async()=>{if(clearing)return;clearing=true;clearButton.disabled=true;++generation;try{const r=await fetch('/logs/clear?token='+encodeURIComponent(clearToken),{method:'POST',cache:'no-store'});if(!r.ok)throw Error();revision='';log.textContent='';status.textContent=paused?'Log gelöscht - pausiert':'Log gelöscht - Live';}catch(e){status.textContent='Log konnte nicht gelöscht werden';}finally{clearing=false;clearButton.disabled=false;}};
let statsBusy=false;
async function refreshStats(){if(statsBusy)return;statsBusy=true;try{const r=await fetch('/logs/stats',{cache:'no-store'});if(!r.ok)throw Error();const v=await r.json();document.getElementById('rfstats').textContent=(v.rfRunning?'Aktiv':'Gestoppt')+' | Messwerte: '+v.rfCount+' | Überschrieben: '+v.rfOverwritten;document.getElementById('rawstats').textContent=(v.rawRunning?'Aktiv':(v.rawCount===v.rawCapacity?'Puffer voll - gestoppt':'Gestoppt'))+' | Pulse: '+v.rawCount+'/'+v.rawCapacity+' | Methode: '+(v.rawRmt?'RMT':'GPIO')+' | Zeit: '+v.rawWall.toFixed(3)+' s | Intervalle: '+v.rawCaptured.toFixed(3)+' s | Differenz: '+(v.rawWall-v.rawCaptured).toFixed(3)+' s | Blöcke: '+v.rawBlocks+' | Leer: '+v.rawEmpty+' | Blockgröße min/max: '+v.rawMin+'/'+v.rawMax+' | Pulse <=2 µs: '+v.rawShort+' | Flankenfehler: '+v.rawEdgeErrors+' | Blockdiagnose: '+v.rawBlockRecords+' | Diagnose nicht gespeichert: '+v.rawBlockDrops+' | ISR-Verlust: '+(v.rawRmt?'n/a':v.rawDropped)+' | Überschrieben: '+v.rawOverwritten;}catch(e){document.getElementById('rfstats').textContent='Statistik nicht verfügbar';document.getElementById('rawstats').textContent='Statistik nicht verfügbar';}finally{statsBusy=false;}}
refresh();setInterval(refresh,500);refreshStats();setInterval(refreshStats,1000);
</script>)HTML";
    sendPage(h);
  });
  web.on("/logs/data",HTTP_GET,[]{
    if(!auth())return;
    web.sendHeader("Cache-Control","no-store");
    String rev=String(Logger::revision());
    if(web.arg("rev")==rev){web.send(204);return;}
    web.sendHeader("X-Log-Revision",rev);
    web.send(200,"text/plain; charset=utf-8",Logger::snapshot());
  });
  web.on("/logs/clear",HTTP_POST,[]{
    if(!allowed()){web.send(403);return;}
    Logger::clear();
    web.sendHeader("Cache-Control","no-store");
    web.send(204);
  });
  web.on("/logs/stats",HTTP_GET,[]{
    if(!auth())return;
    const auto rf=Scanner::state();const auto raw=Sniffer::state();
    String json="{\"rfRunning\":"+String(rf.running?"true":"false")+",\"rfCount\":"+String(Scanner::measurementCount())+",\"rfOverwritten\":"+String(Scanner::overwritten())+",\"rawRunning\":"+String(raw.running?"true":"false")+",\"rawCapacity\":"+String(Sniffer::Capacity)+",\"rawCount\":"+String(raw.count)+",\"rawRmt\":"+String(raw.rmt?"true":"false")+",\"rawWall\":"+String(raw.wallUs/1000000.0,6)+",\"rawCaptured\":"+String(raw.capturedUs/1000000.0,6)+",\"rawEmpty\":"+String(raw.emptyBlocks)+",\"rawMin\":"+String(raw.minBlock)+",\"rawMax\":"+String(raw.maxBlock)+",\"rawShort\":"+String(raw.shortPulses)+",\"rawBlockRecords\":"+String(raw.blockRecords)+",\"rawBlockDrops\":"+String(raw.blockRecordDrops)+",\"rawBlocks\":"+String(raw.blocks)+",\"rawEdgeErrors\":"+String(raw.edgeErrors)+",\"rawDropped\":"+String(raw.dropped)+",\"rawOverwritten\":"+String(raw.overwritten)+"}";
    web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",json);
  });
  web.on("/logs/raw.csv",HTTP_GET,[]{
    if(!auth())return;
    const auto raw=Sniffer::state();
    if(raw.running||Scanner::state().running){web.send(409,"text/plain; charset=utf-8","Bitte Funkaufnahme zuerst stoppen");return;}
    if(!raw.count){web.send(404,"text/plain; charset=utf-8","Keine RAW-Messwerte vorhanden");return;}
    web.sendHeader("Cache-Control","no-store");
    web.sendHeader("Content-Disposition","attachment; filename=raw.csv");
    web.sendHeader("X-RAW-Capture-ID",String(raw.captureId));
    web.sendHeader("X-RAW-Dropped",String(raw.dropped));
    web.sendHeader("X-RAW-Backend",raw.rmt?"RMT":"GPIO");
    web.sendHeader("X-RAW-Blocks",String(raw.blocks));
    web.sendHeader("X-RAW-Empty-Blocks",String(raw.emptyBlocks));
    web.sendHeader("X-RAW-Wall-Seconds",String(raw.wallUs/1000000.0,6));
    web.sendHeader("X-RAW-Captured-Seconds",String(raw.capturedUs/1000000.0,6));
    web.sendHeader("X-RAW-Edge-Errors",String(raw.edgeErrors));
    web.sendHeader("X-RAW-Overwritten",String(raw.overwritten));
    web.setContentLength(CONTENT_LENGTH_UNKNOWN);
    web.send(200,"text/csv","time_us,level,duration_us,block_start\n");
    String chunk;chunk.reserve(4096);
    Sniffer::Pulse p;
    for(uint32_t i=0;i<raw.count;i++){
      if(!Sniffer::pulse(i,p))break;
      chunk+=String(p.us)+","+(p.high?"1":"0")+","+String(p.duration)+","+(p.blockStart?"1":"0")+"\n";
      if(chunk.length()>=3000){web.sendContent(chunk);chunk="";if(!web.client().connected())return;delay(1);}
    }
    if(chunk.length())web.sendContent(chunk);
    web.sendContent("");
  });
  web.on("/logs/raw_blocks.csv",HTTP_GET,[]{
    if(!auth())return;
    const auto raw=Sniffer::state();
    if(raw.running||Scanner::state().running){web.send(409,"text/plain","Bitte Funkaufnahme zuerst stoppen");return;}
    if(!raw.rmt||!raw.blockRecords){web.send(404,"text/plain","Keine RMT Blockdiagnose vorhanden");return;}
    web.sendHeader("Cache-Control","no-store");
    web.sendHeader("Content-Disposition","attachment; filename=raw_blocks.csv");
    web.sendHeader("X-RMT-Idle-Us",String(raw.idleUs));
    web.sendHeader("X-RMT-Filter-Us",String(raw.filterUs));
    web.sendHeader("X-RMT-Block-Records-Dropped",String(raw.blockRecordDrops));
    web.setContentLength(CONTENT_LENGTH_UNKNOWN);
    web.send(200,"text/csv","block_index,first_pulse_index,pulse_count,interval_sum_us,dequeue_us,batch_index,nominal_idle_us,dequeue_gap_estimate_us\n");
    String chunk;chunk.reserve(4096);
    Sniffer::Block b;
    uint64_t previous=0;
    for(uint32_t i=0;i<raw.blockRecords;i++){
      if(!Sniffer::block(i,b))break;
      char line[192];
      // Signed estimate includes idle and scheduling latency; negative values indicate overlap/backlog.
      const int64_t gap=(int64_t)b.readUs-(int64_t)previous-(int64_t)b.durationUs;
      if(i)snprintf(line,sizeof(line),"%lu,%lu,%lu,%lu,%llu,%lu,%lu,%lld\n",(unsigned long)i,(unsigned long)b.firstPulse,(unsigned long)b.pulseCount,(unsigned long)b.durationUs,(unsigned long long)b.readUs,(unsigned long)b.batchIndex,(unsigned long)raw.idleUs,(long long)gap);
      else snprintf(line,sizeof(line),"%lu,%lu,%lu,%lu,%llu,%lu,%lu,\n",(unsigned long)i,(unsigned long)b.firstPulse,(unsigned long)b.pulseCount,(unsigned long)b.durationUs,(unsigned long long)b.readUs,(unsigned long)b.batchIndex,(unsigned long)raw.idleUs);
      previous=b.readUs;chunk+=line;
      if(chunk.length()>=3000){web.sendContent(chunk);chunk="";if(!web.client().connected())return;delay(1);}
    }
    if(chunk.length())web.sendContent(chunk);
    web.sendContent("");
  });
  web.on("/logs/rf.csv",HTTP_GET,[]{
    if(!auth())return;
    if(Scanner::state().running||Sniffer::state().running){web.send(409,"text/plain","Bitte Funkaufnahme zuerst stoppen");return;}
    web.sendHeader("Cache-Control","no-store");
    web.sendHeader("Content-Disposition","attachment; filename=rf.csv");
    web.sendHeader("X-RF-Overwritten",String(Scanner::overwritten()));
    web.setContentLength(CONTENT_LENGTH_UNKNOWN);
    web.send(200,"text/csv","time_us,frequency_hz,rssi_dbm\n");
    String chunk;chunk.reserve(4096);
    Scanner::Measurement m;
    for(unsigned i=0;i<Scanner::measurementCount();++i){
      if(!Scanner::measurement(i,m))break;
      chunk+=String(m.us)+","+String(m.hz)+","+String(m.rssi,1)+"\n";
      if(chunk.length()>=3000){web.sendContent(chunk);chunk="";if(!web.client().connected())return;delay(1);}
    }
    if(chunk.length())web.sendContent(chunk);
    web.sendContent("");
  });
  web.on("/logs/download",HTTP_GET,[]{
    if(!auth())return;
    web.sendHeader("Cache-Control","no-store");
    web.sendHeader("Content-Disposition","attachment; filename=system.log");
    web.send(200,"text/plain; charset=utf-8",Logger::snapshot());
  });
  web.on("/ota",HTTP_GET,[]{
    if(!auth())return;
    String h=pageHead("OTA Firmwareupdate");
    h+="<section><p>Installierte Version: "+htmlEscape(VERSION)+"</p><form id='otaform' method='post' enctype='multipart/form-data' action='/ota?token="+token+"'><input type='file' name='firmware' accept='.bin' required><button id='otabutton'>Firmware installieren</button></form>";
    h+=R"HTML(<div id="otaprogress" hidden><progress id="otabar" max="100" value="0"></progress><p id="otastatus" role="status" aria-live="polite">0 %</p><p>Geraet waehrend des Updates nicht ausschalten.</p></div></section><script>
const form=document.getElementById('otaform'), button=document.getElementById('otabutton'), panel=document.getElementById('otaprogress'), bar=document.getElementById('otabar'), status=document.getElementById('otastatus');
form.addEventListener('submit',function(e){
  e.preventDefault();
  if(button.disabled)return;
  const data=new FormData(form), xhr=new XMLHttpRequest();
  button.disabled=true; form.querySelector('input').disabled=true; panel.hidden=false;bar.value=0;status.textContent='Upload: 0 %';
  xhr.open('POST',form.action);
  xhr.setRequestHeader('X-OTA-Progress','1');
  xhr.upload.onprogress=function(ev){
    if(ev.lengthComputable){const p=Math.min(100,Math.floor(ev.loaded*100/ev.total));bar.value=p;status.textContent='Upload: '+p+' %';}
    else{bar.removeAttribute('value');status.textContent='Firmware wird uebertragen ...';}
  };
  xhr.upload.onload=function(){bar.removeAttribute('value');status.textContent='Upload abgeschlossen. Firmware wird geprueft ...';};
  function failed(message){bar.value=0;status.textContent=message;button.disabled=false;form.querySelector('input').disabled=false;}
  xhr.onload=function(){
    if(xhr.status===200&&xhr.responseText.trim()==='OTA_OK'){bar.value=100;status.textContent='100 % - Update erfolgreich. Geraet startet neu.';}
    else failed('Update fehlgeschlagen (HTTP '+xhr.status+').');
  };
  xhr.onerror=function(){failed('Verbindung unterbrochen. Firmwarestand vor erneutem Upload pruefen.');};
  xhr.onabort=function(){failed('Upload abgebrochen.');};
  xhr.send(data);
});
</script>)HTML";
    sendPage(h);
  });
  web.on("/system",HTTP_GET,[]{
    if(!auth())return;
    String h=pageHead("Systeminformationen");
    h+="<section><p>SSID: "+htmlEscape(savedSSID)+"</p><p>IP: "+WiFi.localIP().toString()+"</p><p>RSSI: "+String(WiFi.RSSI())+" dBm</p><p>CC1101: "+String(radioStatus)+"</p><p>Freier Heap: "+String(ESP.getFreeHeap())+" Bytes</p><p>LittleFS: "+String(fsOK?"OK":"Nicht bereit")+"</p></section>";
    const auto rx=Scanner::state();
    h+="<section><h2>RF Messstatistik</h2><p>Messrate: "+String(rx.rate)+"/s</p><p>Messwerte: "+String(rx.samples)+"</p><p>Max. Messlücke: "+String(rx.maxGapUs/1000.0,2)+" ms</p><p>Verpasste Intervalle: "+String(rx.missedIntervals)+"</p></section>";
    h+="<section><h2>Firmware / Build</h2><pre>"+htmlEscape(BuildInfo::report(VERSION.c_str()))+"</pre></section>";
    h+="<section><form method='post' action='/restart?token="+token+"'><button class='remove'>ESP neu starten</button></form></section>";
    sendPage(h);
  });
  web.on("/restart",HTTP_POST,[]{
    if(!allowed()){web.send(403);return;}
    if(rebootAt || Update.isRunning()){web.send(409,"text/plain","Neustart derzeit nicht möglich");return;}
    Sniffer::stop();
    Scanner::stop();
    Logger::write("INFO","ESP Neustart über WebIF");
    String h=pageHead("ESP Neustart");
    h+="<section>Das Gerät startet neu. <a href='/'>Zur Übersicht</a></section>";
    sendPage(h);
    rebootAt=millis()+1000;
  });
  web.on("/files",HTTP_GET,[]{
    if(!auth())return;
    String h=pageHead("LittleFS / Dateimanager");
    if(fsOK) {
      const size_t total=LittleFS.totalBytes(), used=LittleFS.usedBytes();
      unsigned percent=total?(unsigned)((uint64_t)used*100/total):0;
      h+="<section><h2>Speicher</h2><p>Belegt: "+String(used/1024)+" KiB / "+String(total/1024)+" KiB</p><progress value='"+String(used)+"' max='"+String(total?total:1)+"'></progress><p>Frei: "+String((total>=used?total-used:0)/1024)+" KiB | "+String(percent)+" % belegt</p></section>";
      h+="<section><h2>Gespeicherte Signale und Dateien</h2>";
      File dir=LittleFS.open("/signals");
      unsigned count=0;
      if(dir && dir.isDirectory()){
        File f=dir.openNextFile();
        while(f) {
          String n=f.name();
          int slash=n.lastIndexOf('/');
          if(slash>=0)n=n.substring(slash+1);
          if(!f.isDirectory() && validName(n)) {
            ++count;
            RfsStore::Metadata meta;
            const bool named=n.endsWith(".rfs")&&RfsStore::readMetadata(f,meta);
            const String label=named?meta.name:n;
            h+="<div class='filecard'><b>"+htmlEscape(named?label:n)+"</b><p>"+(named?htmlEscape(n)+" | ":"")+String(f.size())+" Bytes</p><a class='download' href='/download?name="+n+"' download>Download</a>";
            if(named){
              h+="<p>RFS v"+String(meta.version)+" | "+String(meta.hasRaw?"RAW vorhanden":"Nur Analyse")+"</p>";
              h+="<a class='back' href='/rfs/analysis?name="+n+"'>Gespeicherte Analyse ansehen</a>";
            }
            if(named)h+="<form method='post' action='/rfs/rename?token="+token+"&amp;name="+n+"'><button>Dateiname aus Anzeigename</button></form>";
            h+="<form method='post' action='/delete?token="+token+"&amp;name="+n+"'><button class='remove'>Loeschen</button></form></div>";
          }
          f.close();
          f=dir.openNextFile();
        }
        dir.close();
        if(count==0)h+="<p>Noch keine Signaldateien vorhanden. Gespeicherte Aufzeichnungen erscheinen hier mit Download-Button.</p>";
      }else h+="<p>Verzeichnis /signals nicht verfuegbar.</p>";
      h+="</section><section><h2>Datei importieren</h2><form method='post' enctype='multipart/form-data' action='/upload?token="+token+"'><input type='file' name='file' required><button>Upload</button></form></section>";
    }else{
      h+="<section><p>LittleFS nicht bereit. Initialisierung loescht vorhandene LittleFS-Daten, nicht NVS oder Firmware.</p><form method='post' action='/fs/init?token="+token+"'><button>LittleFS initialisieren</button></form></section>";
    }

    sendPage(h);
  });
  web.on("/fs/init",HTTP_POST,[]{
    if(!allowed()||fsOK){web.send(403,"text/plain","Initialisierung nicht verfuegbar");return;}
    LittleFS.end();
    fsOK=LittleFS.begin(true,"/littlefs",10,"littlefs");
    Logger::write(fsOK?"INFO":"ERROR",fsOK?"LittleFS initialisiert":"LittleFS Initialisierung fehlgeschlagen");
    if(!fsOK){web.send(500,"text/plain","LittleFS Initialisierung fehlgeschlagen");return;}
    LittleFS.mkdir("/signals");
    LittleFS.mkdir("/config");
    File cfg=LittleFS.open("/config/wifi.conf","w");
    if(cfg){cfg.println("hostname=cc1101");cfg.println("ssid="+savedSSID);cfg.println("credentials=NVS");cfg.close();}
    String h=pageHead("LittleFS bereit");
    h+="<section><p>LittleFS erfolgreich eingebunden. Das Geraet startet neu.</p></section>";
    sendPage(h);
    rebootAt=millis()+2000;
  });
  web.on("/download",HTTP_GET,[]{
    if(!auth())return;
    String n=web.arg("name");
    if(!fsOK||!validName(n)){web.send(400);return;}
    File f=LittleFS.open(filePath(n),"r");
    if(!f||f.isDirectory()){web.send(404);return;}
    web.sendHeader("Content-Disposition","attachment; filename=\""+n+"\"");
    web.streamFile(f,"application/octet-stream");
    Logger::write("INFO","Datei Download: "+n);
  });
  web.on("/rfs/analysis",HTTP_GET,[]{
    if(!auth())return;
    if(!fsOK){web.send(503,"text/plain","LittleFS nicht bereit");return;}
    if(Sniffer::state().running||Scanner::state().running){web.send(409,"text/plain","Bitte Funkaufnahme zuerst stoppen");return;}
    const String n=web.arg("name");
    if(!validName(n)||!n.endsWith(".rfs")){web.send(400);return;}
    RfsStore::Metadata meta;String summary,error;
    if(!RfsStore::readSummary(n,meta,summary,error)){web.send(400,"text/plain; charset=utf-8",error);return;}
    String h=pageHead("Gespeicherte Analyse");
    h+="<section><h2>"+htmlEscape(meta.name)+"</h2><p>RFS v"+String(meta.version)+" | "+String(meta.hasRaw?"RAW vorhanden":"Nur Analyse")+" | Ursprüngliche Pulse: "+String(meta.observedPulses)+" | CRC geprüft</p><p>Aufgezeichnete Beobachtungen, keine Protokollvalidierung.</p></section>";
    if(!summary.length())h+="<section><p>Keine gespeicherten Analysegruppen vorhanden. RFS-v1 enthält ausschließlich RAW-Messdaten.</p></section>";
    else {
      auto range=[](uint32_t mn,uint32_t mx){return mn?(mn==mx?String(mn):String(mn)+"–"+String(mx))+" µs":String("nicht gemessen");};
      const char* base=summary.c_str();size_t start=0;
      while(start<summary.length()){
        size_t end=start;while(end<summary.length()&&base[end]!='\n')end++;
        RfsFormat::SummaryRecord r;if(!RfsFormat::parseSummaryRow(base+start,end-start,r))break;
        const size_t hexOffset=r.hex-base,preOffset=r.preambleHex-base;
        h+="<section><h2>"+String(r.bits)+" Bit | "+String(r.count)+"×</h2><p>Abschnitte mit Endpause: "+String(r.endCount)+"</p><pre>";
        if(r.preambleBits)h+="Präambel: "+summary.substring(preOffset,preOffset+r.preambleHexLen)+" ("+String(r.preambleBits)+" Bit)\nPause davor: "+range(r.pauseBeforeMin,r.pauseBeforeMax)+"\n";
        String bits;bits.reserve(r.bits);
        for(size_t i=0;i<r.hexLen;i++){const char digit=r.hex[i];const unsigned value=digit<='9'?digit-'0':digit-'A'+10;for(int bit=3;bit>=0&&bits.length()<r.bits;bit--)bits+=(value&(1U<<bit))?'1':'0';}
        h+="HEX: "+summary.substring(hexOffset,hexOffset+r.hexLen)+"\nBIN: "+bits+"\nPause danach: "+range(r.pauseAfterMin,r.pauseAfterMax)+"\nZykluszeit: "+range(r.cycleMin,r.cycleMax)+" ("+String(r.cycleCount)+"× gemessen)</pre></section>";
        start=end+1;
      }
    }
    h+="<a class='back' href='/files'>Zum Dateimanager</a>";sendPage(h);
  });
  web.on("/rfs/rename",HTTP_POST,[]{
    if(!allowed()){web.send(403);return;}
    const String n=web.arg("name");
    if(!fsOK||!validName(n)||!n.endsWith(".rfs")){web.send(400);return;}
    if(Sniffer::state().running||Scanner::state().running){web.send(409,"text/plain","Bitte Funkaufnahme zuerst stoppen");return;}
    String filename,error;
    if(!RfsStore::renameFromDisplayName(n,filename,error)){web.send(400,"text/plain; charset=utf-8",error);return;}
    SignalCatalog::invalidate();
    if(filename!=n)Logger::write("INFO","RFS umbenannt: "+n+" -> "+filename);
    web.sendHeader("Location","/files");web.send(303);
  });
  web.on("/delete",HTTP_POST,[]{
    if(!allowed()){web.send(403);return;}
    String n=web.arg("name");
    if(!fsOK||!validName(n)||!LittleFS.remove(filePath(n))){web.send(400);return;}
    SignalCatalog::invalidate();
    Logger::write("INFO","Datei geloescht: "+n);
    web.sendHeader("Location","/files");web.send(303);
  });
  web.on("/upload",HTTP_POST,[]{
    if(!allowed()){web.send(403);return;}
    Logger::write(uploadOK?"INFO":"WARN",uploadOK?"Datei Upload erfolgreich":"Datei Upload fehlgeschlagen");
    String h=pageHead(uploadOK?"Datei gespeichert":"Upload fehlgeschlagen");
    h+="<a class=\"back\" href=\"/files\">Zum Dateimanager</a>";sendPage(h);
  },[]{
    HTTPUpload &u=web.upload();
    if(u.status==UPLOAD_FILE_START) {
      uploadOK=false; incomingPath="";
      if(allowed()&&fsOK&&validName(u.filename)&&!LittleFS.exists(filePath(u.filename))) {
        incomingPath=filePath(u.filename);
        incoming=LittleFS.open(incomingPath,"w");uploadOK=bool(incoming);
      }
    } else if(u.status==UPLOAD_FILE_WRITE && incoming) {
      if(incoming.write(u.buf,u.currentSize)!=u.currentSize)uploadOK=false;
    } else if(u.status==UPLOAD_FILE_END||u.status==UPLOAD_FILE_ABORTED) {
      if(u.status==UPLOAD_FILE_ABORTED)uploadOK=false;
      if(incoming)incoming.close();
      if(!uploadOK&&incomingPath.length())LittleFS.remove(incomingPath);
      SignalCatalog::invalidate();
    }
  });
  web.on("/ota",HTTP_POST,[]{
    if(!allowed()){web.send(403);return;}
    Logger::write(otaOK?"INFO":"ERROR",otaOK?"OTA erfolgreich":"OTA fehlgeschlagen");
    if(web.header("X-OTA-Progress")=="1"){
      web.send(otaOK?200:500,"text/plain",otaOK?"OTA_OK":"OTA_ERROR");
      if(otaOK)rebootAt=millis()+1500;
      otaOK=false;
      return;
    }
    String h=pageHead(otaOK?"Update erfolgreich":"Update fehlgeschlagen");
    h+=otaOK?"<section>Das Geraet startet neu.</section>":"<a class=\"back\" href=\"/ota\">Zur OTA-Seite</a>";sendPage(h);
    if(otaOK)rebootAt=millis()+1500;
    otaOK=false;
  },[]{
    HTTPUpload &u=web.upload();
    if(u.status==UPLOAD_FILE_START) {
      otaOK=allowed()&&u.filename.endsWith(".bin")&&Update.begin(UPDATE_SIZE_UNKNOWN,U_FLASH);
    } else if(u.status==UPLOAD_FILE_WRITE&&otaOK) {
      if(Update.write(u.buf,u.currentSize)!=u.currentSize){Update.abort();otaOK=false;}
    } else if(u.status==UPLOAD_FILE_END&&otaOK) {
      otaOK=Update.end(true);
    } else if(u.status==UPLOAD_FILE_ABORTED) {
      Update.abort();otaOK=false;
    }
  });
  const char* headers[]={"X-OTA-Progress"};
  web.collectHeaders(headers,1);
  web.begin();
  Logger::write("INFO","Webserver gestartet");
}


void begin(bool storageReady,int radioResult,const char* version) {
  fsOK=storageReady;radioStatus=radioResult;VERSION=version;
  token=randomHex();
  ssid="CC1101-Setup-"+String((uint32_t)ESP.getEfuseMac(),HEX).substring(0,6);
  prefsOK=prefs.begin("rfstudio",false);
  if(prefsOK){
    String credentials=prefs.isKey("wifi")?prefs.getString("wifi",""):String();
    int split=credentials.indexOf('\n');
    if(split>0){savedSSID=credentials.substring(0,split);savedPassword=credentials.substring(split+1);}
  }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("cc1101");
  if(digitalRead(USER_KEY)!=LOW && savedSSID.length() && connectStation(savedSSID,savedPassword)){
    wifiOK=true;setupMode=false;WiFi.setAutoReconnect(true);
    if(MDNS.begin("cc1101"))MDNS.addService("http","tcp",80);
  }else startSetup();
  if(wifiOK)setupWeb();

}
void tick(){
  if(setupMode)dns.processNextRequest();
  if(wifiOK)web.handleClient();
  if(!setupMode){
    if(WiFi.status()==WL_CONNECTED){if(lostSince)Logger::write("INFO","WLAN wieder verbunden");lostSince=0;}
    else if(!lostSince){lostSince=millis();Logger::write("WARN","WLAN Verbindung verloren");}
    else if(millis()-lostSince>30000){startSetup();}
  }
  if(rebootAt && (int32_t)(millis()-rebootAt)>=0)ESP.restart();

}
bool isSetup(){return setupMode;}
bool connected(){return WiFi.status()==WL_CONNECTED;}
bool ready(){return wifiOK;}
String network(){return setupMode?ssid:savedSSID;}
String address(){return (setupMode?WiFi.softAPIP():WiFi.localIP()).toString();}
}



