// Run with: node tests/raw_analysis.test.js
const assert=require('node:assert/strict');
const fs=require('node:fs');
const vm=require('node:vm');
const html=fs.readFileSync('include/raw_analysis_page.h','utf8');
const script=html.match(/<script>([\s\S]*?)<\/script>/)[1];
const elements=new Map();
const element=()=>({value:'',disabled:false,style:{},children:[],replaceChildren(){this.children=[]},append(...children){this.children.push(...children)}});
const context=vm.createContext({TextEncoder,URLSearchParams,rawSaveToken:'test-token',document:{getElementById(id){if(!elements.has(id))elements.set(id,element());return elements.get(id)},createElement:element}});
vm.runInContext(script,context);
const run=code=>vm.runInContext(code,context);
assert.equal(run("bitsToHex('000010101')"),'0A8');
assert.equal(run("bitsToHex('10101010')"),'AA');
assert.equal(run('runLength(205,100)'),2);
assert.equal(run('runLength(150,100)'),0);
assert.equal(run("parseRaw('time_us,level,duration_us,block_start\\n100,1,100,1')[0].start"),true);
assert.throws(()=>run("parseRaw('time_us,level,duration_us,block_start\\n100,2,100,1')"));
run(`const fixture=Array.from({length:32},(_,i)=>({duration:100,level:i%2,start:i%16===0}));`);
assert.equal(run('estimateBitTime(fixture).bitUs'),100);
assert.equal(run('analyse(fixture,100).rows.length'),1);
assert.equal(run('analyse(fixture,100).rows[0].hex'),'5555');
assert.equal(run('analyse(fixture,100).rows[0].count'),2);
assert.equal(run('analyse(fixture,100).rows[0].bits.length'),16);
assert.equal(run('analyse(fixture.slice(0,8),100).rows.length'),0);
assert.equal(run('analyse([{duration:150,level:0,start:true},...fixture],100).rejected'),1);
assert.equal(run('analyse(Array.from({length:100},()=>({duration:3200,level:1,start:false})),100).omitted'),1);
assert.equal(run('estimateBitTime(fixture.slice(0,5))'),null);
// An invalid interval must not join two otherwise short portions into a telegram.
assert.equal(run('analyse([...fixture.slice(0,8),{duration:150,level:1,start:false},...fixture.slice(1,9)],100).rows.length'),0);
run(`const pre=Array.from({length:23},(_,i)=>({duration:400,level:1-i%2,start:i===0}));
const payload=Array.from({length:16},(_,i)=>({duration:400,level:i%2,start:false}));
const gap={duration:4456,level:0,start:false};
const framed=analyse([...pre,gap,...payload,{duration:17705,level:0,start:false}],400,8);`);
assert.equal(run('framed.rows[0].kind'),'Präambel');
assert.equal(run('framed.rows[0].hex'),'AAAAAA');
assert.equal(run('framed.rows[0].pauseAfter.min'),4456);
assert.equal(run('framed.rows[1].kind'),'Bitfolge nach Präambel');
assert.equal(run('framed.rows[1].pauseBefore.min'),4456);
assert.equal(run('framed.rows[1].pauseAfter.min'),17705);
assert.equal(run('framed.records[1].pauseBeforeUs'),4456);
assert.equal(run('framed.records[1].preambleFirst'),0);
assert.equal(run('framed.records[1].pauseAfterUs'),17705);
assert.equal(run('analyse([...pre,gap,{...payload[0],start:true},...payload.slice(1)],400).rows[1].preamble'),null);
// Generic synthetic pulse timing: two directly adjacent measured frames.
run('const serialFrames=analyse([...pre,gap,...payload,{duration:17705,level:0,start:false},...pre.map(p=>({...p,start:false})),gap,...payload,{duration:17000,level:0,start:false}],400,8)');
assert.equal(run('serialFrames.records[1].cycleUs'),23*400+4456+16*400+17705);
assert.equal(run('serialFrames.records[3].cycleUs'),null);
assert.equal(run("summarizeRecords(serialFrames.records,'matched',23).filtered"),0);
assert.equal(run("summarizeRecords(serialFrames.records,'matched',24).rows.length"),0);
assert.equal(run("summarizeRecords(analyse(fixture,100).records,'preamble').rows.length"),0);
assert.equal(run("summarizeRecords(analyse(fixture,100).records,'all').rows.length"),1);
// A block boundary or intervening nonmatching pulse makes the next cycle unknown.
assert.equal(run('analyse([...pre,gap,...payload,{duration:17705,level:0,start:false},...pre,gap],400).records[1].cycleUs'),null);
assert.equal(run('analyse([...pre,gap,...payload,{duration:17705,level:0,start:false},{duration:150,level:1,start:false},...pre.map(p=>({...p,start:false})),gap],400).records[1].cycleUs'),null);
assert.equal(run("analyse([...pre,gap,...payload],400).records[1].termination"),'end');
// Changing the display filter must not affect measured records or their timing.
assert.equal(run("summarizeRecords(serialFrames.records,'matched',23).rows.find(r=>r.preamble).cycle.count"),1);
assert.equal(run("summarizeRecords(serialFrames.records,'matched',23).rows.find(r=>r.preamble).cycle.min"),23*400+4456+16*400+17705);
assert.equal(run("serialFrames.records.length"),4);
run(`el('tolerancePercent').value='25';el('bitUs').value='400';el('gapSymbols').value='8';el('viewMode').value='matched';el('expectedPreamble').value='23';rawPulses=[...pre,gap,...payload,{duration:17705,level:0,start:false}];renderAnalysis();`);
assert.equal(run("el('analysisResults').children.length"),2);
assert.match(run("el('analysisResults').children[1].children[1].textContent"),/Pause davor: 4456 µs/);
assert.match(run("el('analysisResults').children[1].children[1].textContent"),/11.14 Symbole/);
run("el('expectedPreamble').value='24';refreshView();");
assert.equal(run("el('analysisResults').children.length"),0);
assert.equal(run('lastAnalysis.records.length'),2);
// Histogram includes every raw pulse; LOW gaps are counted separately for fit.
run('const sampleStats=pulseStatistics([{duration:394,level:1},{duration:406,level:0},{duration:800,level:1},{duration:4456,level:0},{duration:150,level:0}],400,8,0.25)');
assert.equal(run('sampleStats.accepted'),3);
assert.equal(run('sampleStats.rejected'),1);
assert.equal(run('sampleStats.gaps'),1);
assert.equal(run('sampleStats.median'),400);
assert.equal(run('sampleStats.meanError'),4);
assert.equal(run('sampleStats.overflow.low'),1);
assert.equal(run('sampleStats.bins.reduce((n,b)=>n+b.high+b.low,0)+sampleStats.overflow.high+sampleStats.overflow.low'),5);
assert.equal(run('runLength(460,400,.10)'),0);
assert.equal(run('runLength(460,400,.25)'),1);
assert.equal(run('analyse([{duration:460,level:1,start:true}],400,8,.10).rejected'),1);
assert.equal(run('analyse([{duration:460,level:1,start:true}],400,8,.25).rejected'),0);
assert.equal(run('framed.records[0].pulseCount'),23);
assert.equal(run('framed.records[1].errorSum'),0);
assert.equal(run('summarizeRecords(serialFrames.records).rows.find(r=>r.preamble).pulseCount'),32);
assert.match(run("el('pulseSummary').textContent"),/Gemessene Einzelsymbol-Pulsdauer/);
assert.ok(run("el('pulseHistogram').children.length")>0);
// Archive groups combine duplicate observations without repeating their data.
assert.equal(run("buildArchiveSummary(serialFrames.records,'matched',23).split('\\n').length"),1);
assert.equal(run("buildArchiveSummary(serialFrames.records,'matched',23).split(',')[4]"),'2');
assert.equal(run("buildArchiveSummary(serialFrames.records,'matched',23).split(',')[12]"),'1');
assert.equal(run("buildArchiveSummary(serialFrames.records,'matched',24)"),'');
// Synthetic firmware laboratory reference, not a captured transmission.
run(`const refPairs=[[1,1],[1,1],[1,1],[1,1],[1,1],[1,1],[1,1],[1,11],[1,2],[2,1],[3,1],[1,3],[2,2],[3,16]];
const refPulses=Array.from({length:3},()=>refPairs.flatMap(([h,l])=>[{duration:h*400,level:1,start:false},{duration:l*400,level:0,start:false}])).flat();
refPulses[0].start=true;
const refAnalysis=analyse(refPulses,400,8);`);
assert.equal(run('refAnalysis.records.length'),6);
assert.equal(run('refAnalysis.records[0].bits.length'),15);
assert.equal(run('refAnalysis.records[0].pauseAfterUs'),4400);
assert.equal(run('refAnalysis.records[1].bits.length'),21);
assert.equal(run('refAnalysis.records[1].hex'),'9BA338');
assert.equal(run('refAnalysis.records[1].pauseAfterUs'),6400);
assert.equal(run('refAnalysis.records[1].cycleUs'),25200);
assert.equal(run("summarizeRecords(refAnalysis.records,'matched',15).rows.find(r=>r.preamble).count"),3);
// Saving must refer to the loaded capture generation and last applied analysis.
(async()=>{
  let expectedRaw='1';
  context.fetch=async(path,opts)=>{
    assert.equal(path,'/raw-analysis/save');
    assert.equal(opts.method,'POST');
    assert.equal(opts.body.get('token'),'test-token');
    assert.equal(opts.body.get('capture'),'42');
    assert.equal(opts.body.get('name'),'Testaufnahme');
    assert.equal(opts.body.get('bitTenths'),'4000');
    assert.equal(opts.body.get('tolerance'),'25');
    assert.equal(opts.body.get('includeRaw'),expectedRaw);
    assert.match(opts.body.get('summary'),/^23,AAAAAA,16,/);
    return {ok:true,text:async()=>'Gespeichert'};
  };
  run("captureId='42';el('recordingName').value='Testaufnahme';el('includeRaw').checked=true;el('expectedPreamble').value='23';el('tolerancePercent').value='25';renderAnalysis()");
  assert.equal(run("el('saveRaw').disabled"),false);
  await run("el('saveRaw').onclick()");
  assert.equal(run("el('saveStatus').textContent"),'Gespeichert');
  expectedRaw='0';run("el('includeRaw').checked=false;");
  await run("el('saveRaw').onclick()");
  assert.equal(run("el('saveStatus').textContent"),'Gespeichert');
  console.log('RAW analysis tests passed');
})().catch(err=>{console.error(err);process.exitCode=1;});




