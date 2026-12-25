#pragma once

namespace RawAnalysisPage {
constexpr char Html[] = R"HTML(
<section>
<h2>RAW-Auswertung (BIN / HEX)</h2>
<p>Aufnahme am Gerät stoppen, dann die Messdaten laden. Die Auswertung läuft im Browser.</p>
<button id="loadRaw">RAW-Daten laden</button>
<p id="analysisStatus" role="status">Noch keine Daten geladen.</p>
<label for="bitUs">Bitzeit in µs (leer = automatisch)</label>
<input id="bitUs" type="number" min="10" max="2000" step="0.1" value="400" placeholder="Automatisch" style="width:100%">
<label for="gapSymbols">Pause ab (Symbolzeiten)</label>
<input id="gapSymbols" type="number" min="3" max="100" step="1" value="8" style="width:100%">
<label for="tolerancePercent">Pulstoleranz (% einer Symbolzeit)</label>
<input id="tolerancePercent" type="number" min="5" max="49" step="1" value="25" style="width:100%">
<button id="analyseRaw" disabled>Auswerten</button>
<label for="viewMode">Ansicht</label>
<select id="viewMode" style="width:100%;padding:12px;margin:8px 0;border-radius:8px">
<option value="matched">Passende Präambel</option>
<option value="preamble">Alle Präambeln</option>
<option value="all">Alle Signalabschnitte</option>
</select>
<label for="expectedPreamble">Erwartete Präambellänge (Bit)</label>
<input id="expectedPreamble" type="number" min="12" max="128" step="1" value="23" style="width:100%">
<p>Experimentelle Pegel-Bitfolge, kein verifiziertes Protokolltelegramm. Alternierende Präambeln ab 12 Bit und gemessene LOW-Pausen werden getrennt angezeigt. HEX wird wie in URH rechts mit Nullen auf volle Stellen ergänzt; die angezeigte Bitlänge bleibt unverändert. Messlücken werden nicht aufgefüllt. Zykluszeit wird nur zwischen zusammenhängend gemessenen Präambeln gleicher Bitfolge angezeigt. Der Ansichtsfilter ändert keine RAW-Daten.</p>
</section>
<section><h2>Pulsstatistik</h2><p id="pulseSummary">Keine Auswertung.</p><details><summary>Pulsbreiten-Histogramm (alle RAW-Pulse)</summary><small>HIGH: grün, LOW: blau</small><div id="pulseHistogram"></div></details></section>
<section><h2>Aufnahme speichern</h2>
<label for="recordingName">Anzeigename</label>
<input id="recordingName" maxlength="64" placeholder="Name der Messung" style="width:100%">
<label style="display:block;margin:8px 0"><input type="checkbox" id="includeRaw" checked> Vollständige RAW-Aufnahme mitspeichern</label>
<p>Gespeichert wird die Analyse der gewählten Ansicht. Gleiche Bitfolgen werden zusammengefasst. Ohne RAW-Aufnahme bleiben nur die Analysewerte erhalten.</p>
<button id="saveRaw" disabled>Aufnahme in LittleFS speichern</button>
<p id="saveStatus" role="status">Zuerst RAW-Daten laden und auswerten.</p>
<a class="back" href="/files">Zum Dateimanager</a>
</section>
<section><h2>Ergebnisse</h2><p id="analysisSummary">Keine Auswertung.</p><div id="analysisResults"></div></section>
<script>
'use strict';
const MIN_BITS=16, MAX_BITS=2048, MAX_ROWS=100, MAX_RUN=32, TOLERANCE=0.25;
const el=id=>document.getElementById(id);
let rawPulses=null, lastAnalysis=null, lastConfig=null, captureId=null, saving=false;
function parseRaw(csv){
  const lines=csv.trim().split(/\r?\n/);
  if(lines.shift()!=='time_us,level,duration_us,block_start')throw Error('Unbekanntes RAW-CSV-Format');
  return lines.map(line=>{
    const fields=line.split(',');
    const [time,level,duration,start]=fields.map(Number);
    if(fields.length!==4||!fields.every(v=>/^\d+$/.test(v))||!Number.isSafeInteger(time)||!Number.isSafeInteger(duration)||duration<1||![0,1].includes(level)||![0,1].includes(start))throw Error('Ungültiger RAW-Datensatz');
    return {time,duration,level,start:!!start};
  });
}
function runLength(duration,bitUs,tolerance=TOLERANCE){
  const n=Math.round(duration/bitUs);
  return n>=1&&n<=MAX_RUN&&Math.abs(duration-n*bitUs)<=tolerance*bitUs?n:0;
}
function estimateBitTime(pulses,tolerance=TOLERANCE){
  // Fit a common time unit to a bounded, evenly spaced sample of intervals.
  const sample=[], stride=Math.max(1,Math.ceil(pulses.length/1024));
  for(let i=0;i<pulses.length;i+=stride){const d=pulses[i].duration;if(d>=10&&d<=64000)sample.push(d);}
  if(sample.length<16)return null;
  let best=null;
  for(let t=10;t<=2000;t++){
    let matched=0,single=0,error=0;
    for(const d of sample){const n=runLength(d,t,tolerance);if(n){matched++;if(n===1)single++;error+=Math.abs(d-n*t)/t;}}
    if(matched<sample.length*0.6||single<8)continue;
    const score=(matched+0.1*single-0.2*error)/sample.length;
    if(!best||score>=best.score)best={bitUs:t,score,coverage:matched/sample.length};
  }
  return best;
}
function pulseStatistics(pulses,bitUs,gapSymbols,tolerance){
  const step=Math.max(1,Math.round(bitUs/20)), bins=Array.from({length:80},()=>({high:0,low:0}));
  const overflow={high:0,low:0}, singles=[];
  let accepted=0,rejected=0,gaps=0,errorSum=0;
  for(const p of pulses){
    const b=bins[Math.floor(p.duration/step)]||overflow;
    b[p.level?'high':'low']++;
    if(p.level===0&&p.duration>=gapSymbols*bitUs){gaps++;continue;}
    const n=runLength(p.duration,bitUs,tolerance);
    if(!n){rejected++;continue;}
    accepted++;errorSum+=Math.abs(p.duration-n*bitUs);
    if(n===1)singles.push(p.duration);
  }
  singles.sort((a,b)=>a-b);
  function percentile(q){
    if(!singles.length)return null;
    const i=(singles.length-1)*q,lo=Math.floor(i),hi=Math.ceil(i);
    return singles[lo]+(singles[hi]-singles[lo])*(i-lo);
  }
  return {step,bins,overflow,accepted,rejected,gaps,singleCount:singles.length,median:percentile(0.5),q25:percentile(0.25),q75:percentile(0.75),meanError:accepted?errorSum/accepted:null};
}
function bitsToHex(bits){
  const padded=bits.padEnd(Math.ceil(bits.length/4)*4,'0');
  let hex='';
  for(let i=0;i<padded.length;i+=4)hex+=parseInt(padded.slice(i,i+4),2).toString(16).toUpperCase();
  return hex;
}
function summarizeRecords(records, mode='all', expected=23){
  const rows=[], known=new Map();
  let filtered=0, omitted=0;
  function addRange(row,name,value){
    if(value===null||value===undefined)return;
    if(!row[name])row[name]={min:value,max:value,count:1};
    else {row[name].min=Math.min(row[name].min,value);row[name].max=Math.max(row[name].max,value);row[name].count++;}
  }
  for(const rec of records){
    const preamble=rec.kind==='Präambel'?rec.bits:rec.preamble;
    const matches=!!preamble&&preamble.length===expected;
    if((mode==='matched'&&!matches)||(mode==='preamble'&&!preamble)){filtered++;continue;}
    const key=rec.kind+'|'+(rec.preamble||'')+'|'+rec.bits+'|'+(rec.preamble?rec.termination:'');
    let row=known.get(key);
    if(row)row.count++;
    else if(rows.length<MAX_ROWS){
      row={block:rec.block,first:rec.first,bits:rec.bits,hex:rec.hex,kind:rec.kind,preamble:rec.preamble,count:1,termination:rec.termination,pulseCount:0,errorSum:0,maxError:0,invalidEnds:0};
      rows.push(row);known.set(key,row);
    }else {omitted++;continue;}
    row.pulseCount+=rec.pulseCount;row.errorSum+=rec.errorSum;row.maxError=Math.max(row.maxError,rec.maxError);if(rec.termination==='invalid')row.invalidEnds++;
    addRange(row,'pauseBefore',rec.pauseBeforeUs);
    addRange(row,'pauseAfter',rec.pauseAfterUs);
    addRange(row,'cycle',rec.cycleUs);
  }
  return {rows,filtered,omitted};
}
function analyse(pulses,bitUs,gapSymbols=8,tolerance=TOLERANCE){
  let block=-1,bits='',length=0,first=0,firstUs=0,elapsedUs=0,rejected=0,segments=0,oversized=0,pending=null,previousData=null;
  const records=[];
  let pulseCount=0,errorSum=0,maxError=0;
  function flush(termination,end,pauseAfter=null){
    const alternating=length>=12&&length<=MAX_BITS&&/^(?:01)+0?$|^(?:10)+1?$/.test(bits);
    const preamble=!pending&&alternating&&pauseAfter!==null;
    let rec=null;
    if(preamble||length>=MIN_BITS){
      segments++;
      if(length>MAX_BITS)oversized++;
      else {
        rec={kind:preamble?'Präambel':pending?'Bitfolge nach Präambel':'Pegel-Bitfolge',block,first,end,firstUs,bits,hex:bitsToHex(bits),bitUs,preamble:pending?pending.bits:null,preambleFirst:pending?pending.first:null,preambleStartUs:pending?pending.startUs:null,pauseBeforeUs:pending?pending.pause:null,pauseAfterUs:pauseAfter,termination,cycleUs:null,pulseCount,errorSum,maxError};
        records.push(rec);
      }
    }
    // A next preamble must follow the prior measured trailing LOW gap directly.
    // No estimate across missing blocks, rejected intervals or intervening signals.
    if(preamble&&previousData&&previousData.block===block&&previousData.end+1===first&&previousData.preamble===bits){
      previousData.cycleUs=firstUs-previousData.preambleStartUs;
    }
    previousData=rec&&rec.preamble&&termination==='gap'?rec:null;
    pending=preamble?{bits,first,startUs:firstUs,pause:pauseAfter}:null;
    bits='';length=0;pulseCount=0;errorSum=0;maxError=0;
  }
  for(let i=0;i<pulses.length;i++){
    const p=pulses[i],startUs=elapsedUs;
    elapsedUs+=p.duration;
    if(i===0||p.start){flush('block',i);block++;previousData=null;}
    // Use observed LOW intervals only; never join across RMT block boundaries.
    if(p.level===0&&p.duration>=gapSymbols*bitUs){flush('gap',i,p.duration);continue;}
    const n=runLength(p.duration,bitUs,tolerance);
    if(!n){flush('invalid',i);rejected++;continue;}
    if(!length){first=i;firstUs=startUs;}
    const error=Math.abs(p.duration-n*bitUs);pulseCount++;errorSum+=error;maxError=Math.max(maxError,error);
    length+=n;
    if(length<=MAX_BITS)bits+=String(p.level).repeat(n);
  }
  flush('end',pulses.length);
  const grouped=summarizeRecords(records);
  return {rows:grouped.rows,records,segments,rejected,oversized,omitted:oversized+grouped.omitted};
}
function renderAnalysis(){
  lastAnalysis=null;lastConfig=null;el('saveRaw').disabled=true;
  el('analysisResults').replaceChildren();
  el('analysisSummary').textContent='Keine Auswertung.';
  el('pulseSummary').textContent='Keine Auswertung.';el('pulseHistogram').replaceChildren();
  if(!rawPulses)return;
  const percent=Number(el('tolerancePercent').value);
  if(!Number.isInteger(percent)||percent<5||percent>49){el('analysisSummary').textContent='Pulstoleranz muss zwischen 5 und 49 % liegen.';return;}
  const tolerance=percent/100;
  const input=el('bitUs').value.trim();
  const estimate=input===''?estimateBitTime(rawPulses,tolerance):null;
  const bitUs=input===''?(estimate&&estimate.bitUs):Number(input);
  if(!Number.isFinite(bitUs)||bitUs<10||bitUs>2000){el('analysisSummary').textContent=input===''?'Keine eindeutige Bitzeit schätzbar. Bitzeit manuell eingeben.':'Bitzeit muss zwischen 10 und 2000 µs liegen.';return;}
  const gapSymbols=Number(el('gapSymbols').value);
  if(!Number.isInteger(gapSymbols)||gapSymbols<3||gapSymbols>100){el('analysisSummary').textContent='Pausengrenze muss zwischen 3 und 100 Symbolen liegen.';return;}
  const result=analyse(rawPulses,bitUs,gapSymbols,tolerance);lastAnalysis=result;lastConfig={bitUs,estimate,gapSymbols,tolerance};
  renderPulseStatistics(pulseStatistics(rawPulses,bitUs,gapSymbols,tolerance),bitUs,tolerance);
  renderResults(result,bitUs,estimate,gapSymbols,tolerance);
  el('saveRaw').disabled=!captureId||saving;
}
function renderPulseStatistics(stats,bitUs,tolerance){
  const count=stats.accepted+stats.rejected, pct=count?(100*stats.accepted/count).toFixed(1)+' %':'n/a';
  const measured=stats.singleCount>=8?stats.median.toFixed(1)+' µs (mittlere 50 %: '+stats.q25.toFixed(1)+'–'+stats.q75.toFixed(1)+' µs; '+stats.singleCount+' Pulse; Abweichung zur Vorgabe: '+((stats.median/bitUs-1)*100).toFixed(2)+' %)' :'nicht ausreichend passende Einzelsymbole ('+stats.singleCount+')';
  el('pulseSummary').textContent='Eingestellt: '+bitUs+' µs | Toleranz: ±'+Math.round(tolerance*100)+' % | Gemessene Einzelsymbol-Pulsdauer (Median): '+measured+' | Passend: '+stats.accepted+' von '+count+' Pulsen ('+pct+') | Separat erkannte LOW-Pausen: '+stats.gaps+' | Mittlerer absoluter Pulsfehler: '+(stats.meanError===null?'n/a':stats.meanError.toFixed(1)+' µs')+'. Die Statistik umfasst alle RAW-Signale; der Median ist auf Pulse nahe der eingestellten Symbolzeit beschränkt und wird nicht automatisch übernommen.';
  const container=el('pulseHistogram');container.replaceChildren();
  const buckets=stats.bins.map((b,i)=>({...b,label:(i*stats.step)+'–'+((i+1)*stats.step-1)+' µs'}));
  buckets.push({...stats.overflow,label:'≥ '+(stats.step*stats.bins.length)+' µs'});
  const max=Math.max(1,...buckets.map(b=>b.high+b.low));
  for(const b of buckets){
    if(!b.high&&!b.low)continue;
    const item=document.createElement('div');item.style.margin='9px 0';
    const text=document.createElement('small');text.textContent=b.label+' | HIGH: '+b.high+' | LOW: '+b.low;
    const bar=document.createElement('div');bar.style.height='10px';bar.style.display='flex';bar.style.background='#34434e';bar.style.borderRadius='4px';bar.style.overflow='hidden';
    for(const [count,color] of [[b.high,'#75e0b0'],[b.low,'#6594c8']]){
      const cell=document.createElement('div');cell.style.width=(100*count/max)+'%';cell.style.background=color;bar.append(cell);
    }
    item.append(text,bar);container.append(item);
  }
}
function renderResults(result,bitUs,estimate,gapSymbols,tolerance=TOLERANCE){
  const expected=Number(el('expectedPreamble').value);
  el('analysisResults').replaceChildren();
  if(!Number.isInteger(expected)||expected<12||expected>128){el('analysisSummary').textContent='Präambellänge muss zwischen 12 und 128 Bit liegen.';return;}
  const grouped=summarizeRecords(result.records,el('viewMode').value,expected);
  const paired=result.records.filter(r=>r.preamble!==null);
  const complete=paired.filter(r=>r.termination==='gap').length;
  const cycles=paired.filter(r=>r.cycleUs!==null).length;
  el('analysisSummary').textContent='Bitzeit: '+bitUs+' µs ('+(estimate?'geschätzt, '+Math.round(estimate.coverage*100)+' % der Stichprobe passend':'manuell')+') | Pause ab '+Math.round(gapSymbols*bitUs)+' µs | Erkannte Abschnitte: '+result.segments+' | Mit Präambel: '+paired.length+' | Davon mit Endpause: '+complete+' | Gemessene Zyklen: '+cycles+' | Nicht passende Pulse: '+result.rejected+' | Ausgefiltert: '+grouped.filtered+' | Nicht angezeigt (Limit): '+(result.oversized+grouped.omitted);
  const pauseText=p=>p?(p.min===p.max?p.min:p.min+'–'+p.max)+' µs ('+(p.min===p.max?(p.min/bitUs).toFixed(2):(p.min/bitUs).toFixed(2)+'–'+(p.max/bitUs).toFixed(2))+' Symbole)':'nicht gemessen';
  for(const row of grouped.rows){
    const card=document.createElement('div');card.className='filecard';
    const title=document.createElement('b');
    const status=row.preamble?(row.termination==='gap'?' | mit Endpause':' | unvollständige Begrenzung'):'';
    title.textContent=row.kind+' | '+row.bits.length+' Bit | '+row.count+'×'+status+' | Block '+row.block+' | Puls '+row.first;
    const data=document.createElement('pre');
    data.textContent=(row.preamble?'Präambel: '+bitsToHex(row.preamble)+' ('+row.preamble.length+' Bit)\nPause davor: '+pauseText(row.pauseBefore)+'\n':'')+'HEX: '+row.hex+'\nBIN: '+row.bits+'\nPause danach: '+pauseText(row.pauseAfter)+(row.preamble?'\nZykluszeit: '+(row.cycle?pauseText(row.cycle)+' ('+row.cycle.count+'× gemessen)':'nicht gemessen'):'');
    const quality=document.createElement('small');quality.textContent='Passende Pulse: '+row.pulseCount+' | Mittlere Abweichung: '+(row.pulseCount?(row.errorSum/row.pulseCount).toFixed(1):'n/a')+' µs | Max.: '+row.maxError.toFixed(1)+' µs | Abschnitte mit Abbruch an nicht passendem Puls: '+row.invalidEnds;
    card.append(title,data,quality);el('analysisResults').append(card);
  }
  if(!grouped.rows.length)el('analysisResults').textContent='Keine Abschnitte in dieser Ansicht.';
}
function refreshView(){if(lastAnalysis&&lastConfig)renderResults(lastAnalysis,lastConfig.bitUs,lastConfig.estimate,lastConfig.gapSymbols,lastConfig.tolerance);}
el('viewMode').onchange=refreshView;
el('expectedPreamble').onchange=refreshView;
el('analyseRaw').onclick=renderAnalysis;
function buildArchiveSummary(records,mode,expected){
  const groups=new Map();
  function range(row,minKey,maxKey,value){
    if(value===null)return;
    row[minKey]=row[minKey]?Math.min(row[minKey],value):value;row[maxKey]=Math.max(row[maxKey],value);
  }
  for(const rec of records){
    // Store observations, not guessed or reconstructed bits; standalone preambles
    // are represented with the following observed section where available.
    if(rec.kind==='Präambel')continue;
    if((mode==='matched'&&(!rec.preamble||rec.preamble.length!==expected))||(mode==='preamble'&&!rec.preamble))continue;
    const key=(rec.preamble||'')+'|'+rec.bits;
    let row=groups.get(key);
    if(!row){
      if(groups.size>=64)throw Error('Zu viele unterschiedliche Abschnitte. Ansicht einschränken.');
      row={preBits:rec.preamble?rec.preamble.length:0,preHex:rec.preamble?bitsToHex(rec.preamble):'-',bits:rec.bits.length,hex:rec.hex,count:0,ends:0,beforeMin:0,beforeMax:0,afterMin:0,afterMax:0,cycleMin:0,cycleMax:0,cycles:0};
      groups.set(key,row);
    }
    row.count++;if(rec.pauseAfterUs!==null)row.ends++;if(rec.cycleUs!==null)row.cycles++;
    range(row,'beforeMin','beforeMax',rec.pauseBeforeUs);range(row,'afterMin','afterMax',rec.pauseAfterUs);range(row,'cycleMin','cycleMax',rec.cycleUs);
  }
  const summary=Array.from(groups.values(),r=>[r.preBits,r.preHex,r.bits,r.hex,r.count,r.ends,r.beforeMin,r.beforeMax,r.afterMin,r.afterMax,r.cycleMin,r.cycleMax,r.cycles].join(',')).join('\n');
  if(summary.length>12288)throw Error('Analysebereich zu groß. Ansicht einschränken.');
  return summary;
}
el('saveRaw').onclick=async()=>{
  if(saving||!captureId||!lastConfig)return;
  const name=el('recordingName').value.trim(), expected=Number(el('expectedPreamble').value);
  if(!name||new TextEncoder().encode(name).length>64){el('saveStatus').textContent='Bitte einen Namen mit höchstens 64 UTF-8-Bytes eingeben.';return;}
  if(!Number.isInteger(expected)||expected<12||expected>128){el('saveStatus').textContent='Ungültige Präambellänge.';return;}
  const includeRaw=el('includeRaw').checked;
  let summary;
  try{summary=buildArchiveSummary(lastAnalysis.records,el('viewMode').value,expected);}
  catch(e){el('saveStatus').textContent=e.message;return;}
  if(!summary&&!includeRaw){el('saveStatus').textContent='Keine analysierten Abschnitte in dieser Ansicht.';return;}
  saving=true;el('saveRaw').disabled=true;el('loadRaw').disabled=true;el('analyseRaw').disabled=true;
  const body=new URLSearchParams({token:rawSaveToken,capture:captureId,name,bitTenths:String(Math.round(lastConfig.bitUs*10)),gapSymbols:String(lastConfig.gapSymbols),tolerance:String(Math.round(lastConfig.tolerance*100)),preambleBits:String(expected),includeRaw:includeRaw?'1':'0',summary});
  el('saveStatus').textContent='Aufnahme wird gespeichert und geprüft …';
  try{
    const r=await fetch('/raw-analysis/save',{method:'POST',body,cache:'no-store'});
    const msg=await r.text();if(!r.ok)throw Error(msg);
    el('saveStatus').textContent=msg;
  }catch(e){el('saveStatus').textContent='Speichern fehlgeschlagen: '+e.message;}
  finally{saving=false;el('loadRaw').disabled=false;el('analyseRaw').disabled=!rawPulses;el('saveRaw').disabled=!captureId||!lastConfig;}
};
el('loadRaw').onclick=async()=>{
  const button=el('loadRaw');button.disabled=true;el('analyseRaw').disabled=true;
  rawPulses=null;captureId=null;el('saveStatus').textContent='Zuerst RAW-Daten laden und auswerten.';renderAnalysis();el('analysisStatus').textContent='RAW-Daten werden geladen …';
  try{
    const r=await fetch('/logs/raw.csv',{cache:'no-store'});
    if(!r.ok)throw Error(await r.text());
    captureId=r.headers.get('X-RAW-Capture-ID');
    if(!captureId||!/^\d+$/.test(captureId))throw Error('Aufnahme-ID fehlt');
    rawPulses=parseRaw(await r.text());
    if(!rawPulses.length)throw Error('Keine RAW-Messwerte vorhanden');
    el('analysisStatus').textContent=rawPulses.length+' Pulse geladen. Die Ansicht zeigt diese Aufnahme, bis neu geladen wird.';
    el('analyseRaw').disabled=false;renderAnalysis();
  }catch(e){rawPulses=null;captureId=null;el('analysisStatus').textContent='Laden fehlgeschlagen: '+e.message;}
  finally{button.disabled=false;}
};
</script>)HTML";
}




