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
<p>Experimentelle Pegel-Bitfolge, kein verifiziertes Protokolltelegramm. Alternierende Präambeln ab 12 Bit und gemessene LOW-Pausen werden getrennt angezeigt. HEX wird wie in URH rechts mit Nullen auf volle Stellen ergänzt; die angezeigte Bitlänge bleibt unverändert. Messlücken werden nicht aufgefüllt.</p>
</section>
<section><h2>Ergebnisse</h2><p id="analysisSummary">Keine Auswertung.</p><div id="analysisResults"></div></section>
<script>
'use strict';
const MIN_BITS=16, MAX_BITS=2048, MAX_ROWS=100, MAX_RUN=32, TOLERANCE=0.25;
const el=id=>document.getElementById(id);
let rawPulses=null, lastAnalysis=null;
function parseRaw(csv){
  const lines=csv.trim().split(/\r?\n/);
  if(lines.shift()!=='time_us,level,duration_us,block_start')throw Error('Unbekanntes RAW-CSV-Format');
  return lines.map(line=>{
    const fields=line.split(',');
    const [time,level,duration,start]=fields.map(Number);
    if(fields.length!==4||!fields.every(v=>/^\d+$/.test(v))||!Number.isSafeInteger(time)||!Number.isSafeInteger(duration)||duration<1||![0,1].includes(level)||![0,1].includes(start))throw Error('Ungültiger RAW-Datensatz');
    return {duration,level,start:!!start};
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
function analyse(pulses,bitUs,gapSymbols=8){
  let block=-1, bits='', length=0, first=0, rejected=0, segments=0, omitted=0, pending=null;
  const rows=[], records=[], known=new Map();
  function record(kind,preamble,pauseAfter){
    // Keep each occurrence with its exact timing, independent of grouped display.
    records.push({kind,block,first,bits,hex:bitsToHex(bits),bitUs,preamble:preamble?preamble.bits:null,preambleFirst:preamble?preamble.first:null,pauseBeforeUs:preamble?preamble.pause:null,pauseAfterUs:pauseAfter});
    const key=kind+'|'+(preamble?preamble.bits:'')+'|'+bits;
    function addPause(row,name,value){
      if(value===null)return;
      if(!row[name])row[name]={min:value,max:value};
      else {row[name].min=Math.min(row[name].min,value);row[name].max=Math.max(row[name].max,value);}
    }
    let row=known.get(key);
    if(row)row.count++;
    else if(rows.length<MAX_ROWS){
      row={block,first,bits,hex:bitsToHex(bits),kind,preamble:preamble?preamble.bits:null,count:1};
      rows.push(row);known.set(key,row);
    }else {omitted++;return;}
    addPause(row,'pauseBefore',preamble?preamble.pause:null);
    addPause(row,'pauseAfter',pauseAfter);
  }
  function flush(pauseAfter=null){
    const alternating=length>=12&&length<=MAX_BITS&&/^(?:01)+0?$|^(?:10)+1?$/.test(bits);
    const preamble=!pending&&alternating&&pauseAfter!==null;
    if(preamble||length>=MIN_BITS){
      segments++;
      if(length>MAX_BITS)omitted++;
      else record(preamble?'Präambel':pending?'Bitfolge nach Präambel':'Pegel-Bitfolge',preamble?null:pending,pauseAfter);
    }
    pending=preamble?{bits,first,pause:pauseAfter}:null;
    bits='';length=0;
  }
  for(let i=0;i<pulses.length;i++){
    const p=pulses[i];
    if(i===0||p.start){flush();block++;}
    // Use observed LOW intervals only; never join across RMT block boundaries.
    if(p.level===0&&p.duration>=gapSymbols*bitUs){flush(p.duration);continue;}
    const n=runLength(p.duration,bitUs);
    if(!n){flush();rejected++;continue;}
    if(!length)first=i;
    length+=n;
    if(length<=MAX_BITS)bits+=String(p.level).repeat(n);
  }
  flush();
  return {rows,records,segments,rejected,omitted};
}
function renderAnalysis(){
  lastAnalysis=null;
  el('analysisResults').replaceChildren();
  el('analysisSummary').textContent='Keine Auswertung.';
  if(!rawPulses)return;
  const input=el('bitUs').value.trim();
  const estimate=input===''?estimateBitTime(rawPulses):null;
  const bitUs=input===''?(estimate&&estimate.bitUs):Number(input);
  if(!Number.isFinite(bitUs)||bitUs<10||bitUs>2000){el('analysisSummary').textContent=input===''?'Keine eindeutige Bitzeit schätzbar. Bitzeit manuell eingeben.':'Bitzeit muss zwischen 10 und 2000 µs liegen.';return;}
  const gapSymbols=Number(el('gapSymbols').value);
  if(!Number.isInteger(gapSymbols)||gapSymbols<3||gapSymbols>100){el('analysisSummary').textContent='Pausengrenze muss zwischen 3 und 100 Symbolen liegen.';return;}
  const result=analyse(rawPulses,bitUs,gapSymbols);lastAnalysis=result;
  el('analysisSummary').textContent='Bitzeit: '+bitUs+' µs ('+(estimate?'geschätzt, '+Math.round(estimate.coverage*100)+' % der Stichprobe passend':'manuell')+') | Abschnitte ab '+MIN_BITS+' Bit: '+result.segments+' | Nicht passende Pulse: '+result.rejected+' | Nicht angezeigt: '+result.omitted;
  for(const row of result.rows){
    const card=document.createElement('div');card.className='filecard';
    const title=document.createElement('b');title.textContent=row.kind+' | '+row.bits.length+' Bit | '+row.count+'× | Block '+row.block+' | Puls '+row.first;
    const pauseText=p=>p?(p.min===p.max?p.min:p.min+'–'+p.max)+' µs':'nicht gemessen';
    const data=document.createElement('pre');data.textContent=(row.preamble?'Präambel: '+bitsToHex(row.preamble)+' ('+row.preamble.length+' Bit)\nPause davor: '+pauseText(row.pauseBefore)+'\n':'')+'HEX: '+row.hex+'\nBIN: '+row.bits+'\nPause danach: '+pauseText(row.pauseAfter);
    card.append(title,data);el('analysisResults').append(card);
  }
}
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
