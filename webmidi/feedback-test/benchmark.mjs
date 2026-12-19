import { encodeEdit } from '../tone.mjs';
import { decodeDisplay } from '../display-echo.mjs';

export const intervals = [500, 250, 125, 100, 50, 25, 12];
export const cutoffValue = raw => Math.floor(raw * 100 / 128);
export const rawForDisplay = value => Math.ceil(value * 128 / 100);
export const hex = bytes => Array.from(bytes, n => n.toString(16).padStart(2, '0').toUpperCase()).join(' ');
export function parseCutoff(bytes) {
  const display = decodeDisplay(bytes);
  if (!display) return null;
  const match = display.text.match(/\bTONE-([AB])\s+\d+\s+52\s+VCF FREQ\s+(\d{1,2})\s*$/);
  return match ? {channel: display.channel, tone: match[1] === 'A' ? 1 : 2, value: Number(match[2]), text: display.text} : null;
}
export function plan(sweep) {
  // Distinct values across the entire run prevent a late earlier response from
  // being incorrectly associated with a later command. Prime outside this set.
  let next = 10;
  const make = (interval, count, name) => ({name, interval, values: Array.from({length:count}, () => next++)});
  return [make(1200, 6, 'Isolated edits'), ...(sweep ? intervals.map(ms => make(ms, 10, 'Rate sweep')) : [])];
}
export function makeEdit(channel, tone, expected) {
  const raw = rawForDisplay(expected);
  return {raw, expected, bytes: encodeEdit(channel, tone, 0x22, raw)};
}
export function analyseStage(stage, frames, channel, tone, deadlineMs = 1500) {
  const rx = frames.filter(f => f.cutoff?.channel === channel && f.cutoff.tone === tone && f.t >= stage.start && f.t <= stage.end);
  const edits = stage.edits.map((edit, i) => {
    const next = stage.edits[i+1]?.t ?? Infinity;
    const match = rx.find(frame => frame.t >= edit.t && frame.t <= edit.t+deadlineMs && frame.cutoff.value === edit.expected);
    const latency = match ? match.t-edit.t : null;
    return {...edit, latency, matched: !!match, beforeNext: !!match && match.t < next};
  });
  const seen = edits.filter(e => e.matched).length;
  const beforeNext = edits.filter(e => e.beforeNext).length;
  const last = edits.at(-1);
  const final = !!last?.matched && rx.at(-1)?.cutoff.value === last.expected;
  const latencies = edits.filter(e => e.matched).map(e => e.latency).sort((a,b) => a-b);
  const p95 = latencies.length ? latencies[Math.ceil(latencies.length*.95)-1] : null;
  const actualInterval = edits.length > 1 ? (edits.at(-1).t-edits[0].t)/(edits.length-1) : null;
  return {sent:edits.length, seen, beforeNext, final, p95, max:latencies.at(-1) ?? null, actualInterval,
    status: edits.length !== stage.values.length ? 'Incomplete' : seen === edits.length && beforeNext === edits.length && final ? 'All edits timely' : seen === edits.length && final ? 'All seen, some late' : final ? 'Final value only / coalesced' : 'Final value not confirmed', edits};
}

// Recall-mode expectations use the patch summary layout confirmed on hardware:
// Tone B occupies positions 26–27, Tone A occupies positions 30–31.
export const patchLabel = slot => `${'ABCDEFGH'[Math.floor(slot/8)]}${slot%8+1}`;
export function parseRecallDisplay(bytes) {
  const display = decodeDisplay(bytes);
  if (!display) return null;
  const patch = display.text.match(/^([IC])-([A-H])([1-8])/);
  if (!patch) return null;
  const patchSlot = (patch[1]==='C'?64:0)+'ABCDEFGH'.indexOf(patch[2])*8+Number(patch[3])-1;
  const toneEdit = display.text.match(/\bTONE-([AB])\s+(\d{1,2})\b/);
  const tones = {};
  if (toneEdit) tones[toneEdit[1]==='A'?1:2]=Number(toneEdit[2]);
  else if (!/\bTONE-[AB]\b/.test(display.text)) {
    for (const [tone,start] of [[1,30],[2,26]]) {
      const value=display.text.slice(start,start+2).trim();
      if (/^\d{1,2}$/.test(value)) tones[tone]=Number(value);
    }
  }
  return {channel:display.channel,patchSlot,tones,text:display.text};
}
export function recallPlan(patches, tones) {
  if (patches.length!==2||patches[0]===patches[1]||!patches.every(n=>Number.isInteger(n)&&n>=0&&n<64) ||
      tones.length!==2||tones[0]===tones[1]||!tones.every(n=>Number.isInteger(n)&&n>=1&&n<=99)) throw new RangeError('Choose two distinct internal patches and two distinct Tone numbers (1–99).');
  return [{kind:'patch',name:'Patch recall',tone:null,prime:patches[0],values:[patches[1],patches[0],patches[1]],interval:2500},
    ...[1,2].map(tone=>({kind:'tone',name:`Tone ${tone===1?'A':'B'} load`,tone,prime:tones[0],values:[tones[1],tones[0],tones[1]],interval:2500}))];
}
export function analyseRecall(stage, frames, channel) {
  const edits=stage.edits.map((edit,i)=>{
    const next=stage.edits[i+1]?.t??stage.end;
    const rx=frames.filter(f=>f.t>=edit.t&&f.t<next&&f.t<=edit.t+stage.interval);
    const displayMatch=f=>f.recallDisplay?.channel===channel&&(stage.kind==='patch'?f.recallDisplay.patchSlot===edit.expected:f.recallDisplay.tones[stage.tone]===edit.expected);
    const matching=rx.find(displayMatch);
    const native=rx.find(f=>f.native?.kind==='recall' && (stage.kind==='patch'?f.native.tone===null&&f.native.number===edit.expected:f.native.tone===stage.tone&&f.native.number+1===edit.expected));
    const apr=rx.filter(f=>['patch','snapshot'].includes(f.native?.kind)).length;
    const displayFrames=rx.filter(f=>f.recallDisplay?.channel===channel);
    const finalDisplay=displayFrames.filter(f=>stage.kind==='patch'||Object.hasOwn(f.recallDisplay.tones,stage.tone)).at(-1);
    return {...edit,displayMatched:!!matching,displayLatency:matching?matching.t-edit.t:null,finalDisplay:!!finalDisplay&&displayMatch(finalDisplay),nativeMatched:!!native,nativeLatency:native?native.t-edit.t:null,apr,displayFrames:displayFrames.length,sysexFrames:rx.length};
  });
  const seen=edits.filter(e=>e.displayMatched).length,native=edits.filter(e=>e.nativeMatched).length,final=edits.filter(e=>e.finalDisplay).length;
  const apr=edits.reduce((n,e)=>n+e.apr,0), rx=edits.reduce((n,e)=>n+e.sysexFrames,0);
  const latencies=edits.filter(e=>e.displayMatched).map(e=>e.displayLatency).sort((a,b)=>a-b);
  const status=edits.length!==stage.values.length?'Incomplete':seen===edits.length&&final===edits.length?'All recalls mirrored':seen===0&&rx===0?'No return SysEx':seen===0?'No matching display': 'Partial display feedback';
  return {sent:edits.length,seen,native,final,apr,rx,p95:latencies.length?latencies[Math.ceil(latencies.length*.95)-1]:null,status,edits};
}
