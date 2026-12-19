import { decodeDisplay } from '../display-echo.mjs';
import { encodePatchRecall, encodeToneLoad, decodeFeedback } from '../tone.mjs';
import { analyseStage, plan, makeEdit, parseCutoff, hex, parseRecallDisplay, recallPlan, analyseRecall, patchLabel } from './benchmark.mjs';
const $ = id => document.getElementById(id);
const api = '/api/display-feedback-tests';
const pendingKey = 'mks70-feedback-test-pending-v1';
let midi, input, output, run, running = false, stopped = false, saving = false, timer, wake, origin, frames = [];
let rxCounts={midi:0,sysex:0,display:0};
function rxStatus() {$("rx-status").textContent=`MIDI received: ${rxCounts.midi} · SysEx: ${rxCounts.sysex} · Display frames: ${rxCounts.display}`;}
const now = () => performance.now()-origin;
const delay = ms => new Promise(resolve => {wake=resolve; timer=setTimeout(()=>{wake=null;resolve();}, ms);});
const selected = () => ({channel:Number($('channel').value),tone:Number($('tone').value)});
for (let c=1;c<=16;c++) $('channel').add(new Option(String(c),String(c)));
for(const id of ['patch1','patch2']) for(let slot=0;slot<64;slot++) $(id).add(new Option(patchLabel(slot),String(slot)));
$('patch2').value='1';
$('channel').value='3'; // channel observed in previous physical captures; user can change it
function buttons() {
  for (const id of ['input','output','channel','tone','mode','confirm','note','patch1','patch2','tone1','tone2']) $(id).disabled=running || (['input','output'].includes(id) && !midi);
  $('start').disabled=running || saving || !input || !output || !$('confirm').checked || !!run && !run.saved;
  $('stop').disabled=!running;
  $('save').disabled=running || saving || !run || !!run.saved;
  $('save').textContent=run?.saved?'Saved ✓':saving?'Saving…':'Save / retry';
  $('download').disabled=running || !run;
}
function stop(reason) {
  if (!running) return;
  stopped=true; run.stopReason=reason;
  clearTimeout(timer); if (wake) { const resolve=wake;wake=null;resolve(); }
}
function receive(event) {
  if (event.currentTarget && event.currentTarget!==input) return;
  const bytes=event.data;
  rxCounts.midi++;if(running)run.rxCounts.midi++;
  if (bytes[0]!==0xf0) {rxStatus();return;}
  rxCounts.sysex++;if(running)run.rxCounts.sysex++;
  const display=decodeDisplay(bytes);
  if(display){rxCounts.display++;if(running)run.rxCounts.display++;}
  rxStatus();
  if (display) $('live').textContent=display.text;
  if (!running) return;
  if (frames.length>=2000) {stop('Receive log limit reached');return;}
  frames.push({t:now(),hex:hex(bytes),cutoff:parseCutoff(bytes),recallDisplay:parseRecallDisplay(bytes),native:decodeFeedback(Array.from(bytes),run.channel),text:display?.text ?? null,attributes:display?.attributes ?? null});
}
function ports() {
  const nextIn=midi.inputs.get($('input').value), nextOut=midi.outputs.get($('output').value);
  if (running && (nextIn!==input || nextOut!==output || input?.state!=='connected' || output?.state!=='connected')) stop('MIDI port disconnected or changed');
  if (input) input.onmidimessage=null;
  if(nextIn!==input){rxCounts={midi:0,sysex:0,display:0};rxStatus();$('live').textContent='Waiting for display';}
  input=nextIn?.state==='connected'?nextIn:null;output=nextOut?.state==='connected'?nextOut:null;
  if (input) input.onmidimessage=receive;
  $('status').textContent=input&&output?`Ready · ${input.name} → listen; ${output.name} → send. Verify channel and rack settings.`:'Select both MIDI ports.';
  buttons();
}
function refresh() {
  for (const [id,list] of [['input',midi.inputs],['output',midi.outputs]]) {
    const el=$(id),previous=el.value;el.replaceChildren(new Option('Select interface',''));
    for (const port of list.values()) if (port.state==='connected') el.add(new Option(port.name||port.id,port.id));
    if ([...el.options].some(o=>o.value===previous)&&previous) el.value=previous;
    else if (el.options.length===2) el.selectedIndex=1;
  }
  ports();
}
$('connect').onclick=async()=>{try {midi=await navigator.requestMIDIAccess({sysex:true});if (!midi.sysexEnabled) throw Error('SysEx permission required');$('connect').disabled=true;$('connect').textContent='MIDI enabled';midi.addEventListener('statechange',refresh);refresh();}catch(e){$('status').textContent=`MIDI unavailable: ${e.message}`;}};
$('input').onchange=$('output').onchange=ports;$('confirm').onchange=buttons;
function modeChanged(){const recall=$('mode').value==='recall';$('recall-options').hidden=!recall;$('cutoff-description').hidden=recall;$('edit-tone-label').hidden=recall;}
$('mode').onchange=modeChanged;modeChanged();
$('stop').onclick=()=>stop('Stopped by operator');
window.addEventListener('visibilitychange',()=>{if(document.hidden)stop('Test page hidden — browser timer accuracy not assured');});
function render() {
  const recall=run.mode==='recall';
  $('headings').replaceChildren(...(recall?['Operation','Display matched','Final display','Native PGR','APR frames','p95 latency','Result']:['Interval','Seen','Before next','Final','p95 latency','Result']).map(label=>{const th=document.createElement('th');th.textContent=label;return th;}));
  $('cutoff-explanation').hidden=recall;$('recall-explanation').hidden=!recall;
  $('results').replaceChildren();
  for (const s of run.stages) {
    if (!s.result) continue;
    const r=s.result,row=document.createElement('tr');
    const vals=recall?[s.name,`${r.seen}/${r.sent}`,`${r.final}/${r.sent}`,`${r.native}/${r.sent}`,String(r.apr),r.p95===null?'—':`${r.p95.toFixed(1)} ms`,r.status]:[`${s.interval} ms${r.actualInterval!==null?` (actual ${r.actualInterval.toFixed(1)})`:''}`,`${r.seen}/${r.sent}`,`${r.beforeNext}/${r.sent}`,r.final?'Yes':'No',r.p95===null?'—':`${r.p95.toFixed(1)} ms`,r.status];
    for (const v of vals) {const td=document.createElement('td');td.textContent=v;row.append(td);} $('results').append(row);
  }
  const result=run.stages.filter(s=>s.result);
  const timely=result.filter(s=>s.result.status===(recall?'All recalls mirrored':'All edits timely'));
  $('summary').textContent=recall?`${run.stopReason||'Run completed'}. ${timely.length}/${result.length} groups mirrored every measured recall. ${frames.length||run.frames.length} total received SysEx frames.`:`${run.stopReason||'Run completed'}. ${timely.length}/${result.length} completed stages returned every edit before the next. One run is indicative, not a reliability guarantee.`;
  if(!run.frames.length) $('summary').textContent+=' No return SysEx received during this run. Verify the live receive path with a front-panel Patch recall.';
  $('detail').textContent=JSON.stringify(run,null,2);
}
function persist() {try {localStorage.setItem(pendingKey,JSON.stringify(run));}catch { $('save-status').textContent='Local draft storage unavailable; download JSON if saving fails.'; }}
function transmit(value, stage) {
  if (stopped) return;
  const edit=makeEdit(run.channel,run.tone,value), event={t:now(),raw:edit.raw,expected:value,hex:hex(edit.bytes)};
  output.send(edit.bytes); // immediate, never queue future messages
  if (stage) stage.edits.push(event);else run.prime=event;
}
async function runRecall(specs) {
  for(const spec of specs) {
    if(stopped)break;
    const stage={...spec,start:now(),edits:[]};run.stages.push(stage);
    const send=value=>{const bytes=spec.kind==='patch'?encodePatchRecall(run.channel,'internal',value):encodeToneLoad(run.channel,spec.tone,value);const event={t:now(),expected:value,hex:hex(bytes)};output.send(bytes);return event;};
    $('progress').textContent=`${spec.name} · priming`;
    stage.prime=send(spec.prime);await delay(spec.interval);
    for(const [i,value] of spec.values.entries()){
      if(stopped)break;
      $('progress').textContent=`${spec.name} · ${spec.kind==='patch'?patchLabel(value):value} · ${i+1}/${spec.values.length}`;
      stage.edits.push(send(value));await delay(spec.interval);
    }
    stage.end=now();stage.result=analyseRecall(stage,frames,run.channel);render();
    if(!stopped)await delay(500);
  }
}
$('start').onclick=async()=>{
  if (running||!input||!output||!$('confirm').checked||run&&!run.saved) return;
  let specs;
  if($('mode').value==='recall') {try{specs=recallPlan([Number($('patch1').value),Number($('patch2').value)],[Number($('tone1').value),Number($('tone2').value)]);}catch(e){$('progress').textContent=e.message;return;}}
  running=true;stopped=false;frames=[];origin=performance.now();
  run={version:1,id:crypto.randomUUID(),startedAt:new Date().toISOString(),...selected(),input:input.name||input.id,output:output.name||output.id,mode:$('mode').value,note:$('note').value.trim(),rxCounts:{midi:0,sysex:0,display:0},preflightRx:{...rxCounts},stages:[],frames};
  $('results').replaceChildren();$('save-status').textContent='';buttons();
  try {
    if(specs) await runRecall(specs);
    else {
    // Prime to a value outside measured values; not counted as an edit. If it
    // was already selected, no snapshot is required for this preparatory step.
    $('progress').textContent='Priming cutoff…';transmit(5,null);await delay(1500);
    for (const spec of plan(run.mode==='sweep')) {
      if(stopped)break;
      const stage={...spec,start:now(),edits:[]};run.stages.push(stage);
      for(const [i,value] of spec.values.entries()) {
        if(stopped)break;
        $('progress').textContent=`${spec.name} · ${spec.interval} ms · ${i+1}/${spec.values.length}`;
        transmit(value,stage);
        if(i<spec.values.length-1)await delay(spec.interval);
      }
      if(!stopped){$('progress').textContent='Waiting for final display…';await delay(1500);}
      stage.end=now();stage.result=analyseStage(stage,frames,run.channel,run.tone);render();
      if(spec.name==='Isolated edits'&&stage.result.status!=='All edits timely'){stop('Isolated test did not pass; faster tests skipped');break;}
      if(!stage.result.final){stop('Final cutoff not confirmed; faster tests skipped');break;}
      if(!stopped)await delay(500);
    }
    }
  }catch(e){run.stopReason=`Test error: ${e.message}`;}
  finally {
    // If a send threw, still retain the partial run and mark incomplete stage.
    const stage=run.stages.at(-1);if(stage&&!stage.result){stage.end=now();stage.result=run.mode==='recall'?analyseRecall(stage,frames,run.channel):analyseStage(stage,frames,run.channel,run.tone);}
    run.finishedAt=new Date().toISOString();running=false; $('progress').textContent='Stopped sending. Recall your scratch Patch when finished.';render();persist();buttons();await save();
  }
};
async function save(){
  if(saving||running||!run||run.saved)return;
  saving=true;buttons();$('save-status').textContent='Saving…';
  try{const response=await fetch(api,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(run)});const result=await response.json();if(!response.ok)throw Error(result.error||'Save failed');run.saved=true;try{localStorage.removeItem(pendingKey);}catch{}$('save-status').textContent=`Automatically saved to research log · ${result.id}`;}
  catch(e){$('save-status').textContent=`Not confirmed saved: ${e.message}. Retry after restarting server, or download JSON.`;persist();}
  finally{saving=false;buttons();}
}
$('save').onclick=save;
$('download').onclick=()=>{if(!run)return;const href=URL.createObjectURL(new Blob([JSON.stringify(run,null,2)],{type:'application/json'}));const a=document.createElement('a');a.href=href;a.download=`mks70-feedback-${run.id}.json`;a.click();setTimeout(()=>URL.revokeObjectURL(href),1000);};
try{const previous=localStorage.getItem(pendingKey);if(previous){run=JSON.parse(previous);render();$('save-status').textContent='Recovered unsaved run. Save or retry before starting another.';}}catch{}
buttons();

fetch(api,{cache:"no-store"}).then(async response=>{if(!response.ok||!(await response.json()).recall)throw Error("Server needs restart");}).catch(()=>{if(!running&&!saving)$("save-status").textContent="Restart the Terminal server to enable automatic saving. JSON download is available after the run.";});
