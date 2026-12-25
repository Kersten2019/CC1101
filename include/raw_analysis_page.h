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
<section><h2>Ergebnisse</h2><p id="analysisSummary">Keine Auswertung.</p><div id="analysisResults"></div></section>
<script>
'use strict';
const MIN_BITS=16, MAX_BITS=2048, MAX_ROWS=100, MAX_RUN=32, TOLERANCE=0.25;
const el=id=>document.getElementById(id);
let rawPulses=null, lastAnalysis=null, lastConfig=null;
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
function runLength(duration,bitUs){
  const n=Math.round(duration/bitUs);
  return n>=1&&n<=MAX_RUN&&Math.abs(duration-n*bitUs)<=TOLERANCE*bitUs?n:0;
}
function estimateBitTime(pulses){
  // Fit a common time unit to a bounded, evenly spaced sample of intervals.
  const sample=[], stride=Math.max(1,Math.ceil(pulses.length/1024));
  for(let i=0;i<pulses.length;i+=stride){const d=pulses[i].duration;if(d>=10&&d<=64000)sample.push(d);}
  if(sample.length<16)return null;
  let best=null;
  for(let t=10;t<=2000;t++){
    let matched=0,single=0,error=0;
    for(const d of sample){const n=runLength(d,t);if(n){matched++;if(n===1)single++;error+=Math.abs(d-n*t)/t;}}
    if(matched<sample.length*0.6||single<8)continue;
    const score=(matched+0.1*single-0.2*error)/sample.length;
    if(!best||score>=best.score)best={bitUs:t,score,coverage:matched/sample.length};
  }
  return best;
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
      row={block:rec.block,first:rec.first,bits:rec.bits,hex:rec.hex,kind:rec.kind,preamble:rec.preamble,count:1,termination:rec.termination};
      rows.push(row);known.set(key,row);
    }else {omitted++;continue;}
    addRange(row,'pauseBefore',rec.pauseBeforeUs);
    addRange(row,'pauseAfter',rec.pauseAfterUs);
    addRange(row,'cycle',rec.cycleUs);
  }
  return {rows,filtered,omitted};
}
function analyse(pulses,bitUs,gapSymbols=8){
  let block=-1,bits='',length=0,first=0,firstUs=0,elapsedUs=0,rejected=0,segments=0,oversized=0,pending=null,previousData=null;
  const records=[];
  function flush(termination,end,pauseAfter=null){
    const alternating=length>=12&&length<=MAX_BITS&&/^(?:01)+0?$|^(?:10)+1?$/.test(bits);
    const preamble=!pending&&alternating&&pauseAfter!==null;
    let rec=null;
    if(preamble||length>=MIN_BITS){
      segments++;
      if(length>MAX_BITS)oversized++;
      else {
        rec={kind:preamble?'Präambel':pending?'Bitfolge nach Präambel':'Pegel-Bitfolge',block,first,end,firstUs,bits,hex:bitsToHex(bits),bitUs,preamble:pending?pending.bits:null,preambleFirst:pending?pending.first:null,preambleStartUs:pending?pending.startUs:null,pauseBeforeUs:pending?pending.pause:null,pauseAfterUs:pauseAfter,termination,cycleUs:null};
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
    bits='';length=0;
  }
  for(let i=0;i<pulses.length;i++){
    const p=pulses[i],startUs=elapsedUs;
    elapsedUs+=p.duration;
    if(i===0||p.start){flush('block',i);block++;previousData=null;}
    // Use observed LOW intervals only; never join across RMT block boundaries.
    if(p.level===0&&p.duration>=gapSymbols*bitUs){flush('gap',i,p.duration);continue;}
    const n=runLength(p.duration,bitUs);
    if(!n){flush('invalid',i);rejected++;continue;}
    if(!length){first=i;firstUs=startUs;}
    length+=n;
    if(length<=MAX_BITS)bits+=String(p.level).repeat(n);
  }
  flush('end',pulses.length);
  const grouped=summarizeRecords(records);
  return {rows:grouped.rows,records,segments,rejected,oversized,omitted:oversized+grouped.omitted};
}
function renderAnalysis(){
  lastAnalysis=null;lastConfig=null;
  el('analysisResults').replaceChildren();
  el('analysisSummary').textContent='Keine Auswertung.';
  if(!rawPulses)return;
  const input=el('bitUs').value.trim();
  const estimate=input===''?estimateBitTime(rawPulses):null;
  const bitUs=input===''?(estimate&&estimate.bitUs):Number(input);
  if(!Number.isFinite(bitUs)||bitUs<10||bitUs>2000){el('analysisSummary').textContent=input===''?'Keine eindeutige Bitzeit schätzbar. Bitzeit manuell eingeben.':'Bitzeit muss zwischen 10 und 2000 µs liegen.';return;}
  const gapSymbols=Number(el('gapSymbols').value);
  if(!Number.isInteger(gapSymbols)||gapSymbols<3||gapSymbols>100){el('analysisSummary').textContent='Pausengrenze muss zwischen 3 und 100 Symbolen liegen.';return;}
  const result=analyse(rawPulses,bitUs,gapSymbols);lastAnalysis=result;lastConfig={bitUs,estimate,gapSymbols};
  renderResults(result,bitUs,estimate,gapSymbols);
}
function renderResults(result,bitUs,estimate,gapSymbols){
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
    card.append(title,data);el('analysisResults').append(card);
  }
  if(!grouped.rows.length)el('analysisResults').textContent='Keine Abschnitte in dieser Ansicht.';
}
function refreshView(){if(lastAnalysis&&lastConfig)renderResults(lastAnalysis,lastConfig.bitUs,lastConfig.estimate,lastConfig.gapSymbols);}
el('viewMode').onchange=refreshView;
el('expectedPreamble').onchange=refreshView;
el('analyseRaw').onclick=renderAnalysis;
el('loadRaw').onclick=async()=>{
  const button=el('loadRaw');button.disabled=true;el('analyseRaw').disabled=true;
  rawPulses=null;renderAnalysis();el('analysisStatus').textContent='RAW-Daten werden geladen …';
  try{
    const r=await fetch('/logs/raw.csv',{cache:'no-store'});
    if(!r.ok)throw Error(await r.text());
    rawPulses=parseRaw(await r.text());
    if(!rawPulses.length)throw Error('Keine RAW-Messwerte vorhanden');
    el('analysisStatus').textContent=rawPulses.length+' Pulse geladen. Die Ansicht zeigt diese Aufnahme, bis neu geladen wird.';
    el('analyseRaw').disabled=false;renderAnalysis();
  }catch(e){rawPulses=null;el('analysisStatus').textContent='Laden fehlgeschlagen: '+e.message;}
  finally{button.disabled=false;}
};
</script>)HTML";
}

