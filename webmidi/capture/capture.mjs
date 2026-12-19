import { decodeDisplay, isDisplayMessage } from '../display-echo.mjs';
const $ = id => document.getElementById(id);
const api = '/api/display-captures';
let midi, input, latest, frozen, recording, timer;
let count = 0, saving = false;
const hex = bytes => Array.from(bytes, b => b.toString(16).padStart(2, '0').toUpperCase()).join(' ');
const display = frame => decodeDisplay(Uint8Array.from(frame.hex.split(' '), x => parseInt(x, 16)));
function describe(frame) {
  const parsed = display(frame);
  return `${frame.receivedAt}  ${parsed ? `CH ${parsed.channel} |${parsed.text}|\nATTR ${parsed.attributes.join('')}` : 'Unrecognised display format'}\n${frame.hex}`;
}
function buttons() {
  $('freeze').disabled = !latest || !!recording || saving;
  $('record').disabled = !input || !!recording || saving;
  $('save').disabled = !frozen || !!recording || saving;
  $('input').disabled = !midi || !!recording || saving;
}
function receive(event) {
  if (event.currentTarget && event.currentTarget !== input) return;
  const bytes = event.data;
  if (!isDisplayMessage(bytes)) return;
  latest = {receivedAt: new Date().toISOString(), hex: hex(bytes)};
  const parsed = decodeDisplay(bytes);
  $('live').textContent = parsed?.text ?? 'Unrecognised display frame';
  $('live-meta').textContent = `${++count} frames · ${parsed ? `Channel ${parsed.channel} · Attributes ${parsed.attributes.join('')}` : 'Invalid / unknown format'} · ${new Date(latest.receivedAt).toLocaleTimeString()}`;
  if (recording && recording.frames.length < 200) recording.frames.push(latest);
  buttons();
}
function selectInput() {
  const next = midi?.inputs.get($('input').value);
  if (next === input) return;
  if (input) input.onmidimessage = null;
  input = next?.state === 'connected' ? next : null;
  latest = null; count = 0;
  $('live').textContent = 'Waiting for display'; $('live-meta').textContent = 'No frames received';
  if (input) input.onmidimessage = receive;
  $('status').textContent = input ? `Listening to ${input.name || input.id}. Change a screen on the MKS-70.` : 'Select the UM-ONE MIDI input.';
  buttons();
}
function refresh() {
  const previous = $('input').value;
  $('input').replaceChildren(new Option('Select interface', ''));
  for (const port of midi.inputs.values()) if (port.state === 'connected') $('input').add(new Option(port.name || port.id, port.id));
  if ([...$('input').options].some(o => o.value === previous)) $('input').value = previous;
  else if ($('input').options.length === 2) $('input').selectedIndex = 1;
  if (recording && input !== midi.inputs.get($('input').value)) finishRecording();
  selectInput(); buttons();
}
$('connect').onclick = async () => {
  try {
    midi = await navigator.requestMIDIAccess({sysex:true});
    if (!midi.sysexEnabled) throw Error('SysEx permission not granted');
    $('connect').disabled = true; $('connect').textContent = 'MIDI enabled';
    midi.addEventListener('statechange', refresh); refresh();
  } catch (e) { $('status').textContent = `MIDI unavailable: ${e.message}. Use desktop Chrome or Edge.`; }
};
$('input').onchange = selectInput;
function showFrozen(capture) {
  frozen = capture;
  const last = capture.frames.at(-1);
  $('frozen').textContent = display(last)?.text ?? 'Unrecognised display frame';
  $('frozen-info').textContent = `${capture.frames.length} frame(s) · ${capture.source} · ${new Date(last.receivedAt).toLocaleTimeString()}`;
  $('raw').textContent = capture.frames.map(describe).join('\n\n');
  $('save-status').textContent = 'Add your observation, then save.';
  buttons(); $('note').focus();
}
$('freeze').onclick = () => showFrozen({source:input.name || input.id, frames:[latest]});
function finishRecording() {
  clearTimeout(timer);
  const capture = recording; recording = null;
  $('record').textContent = 'Record 5 seconds';
  if (capture?.frames.length) showFrozen(capture);
  else $('save-status').textContent = 'No frames received. Change a screen and try again.';
  buttons();
}
$('record').onclick = () => {
  recording = {source:input.name || input.id, frames:latest ? [latest] : []};
  $('record').textContent = 'Recording…';
  $('save-status').textContent = 'Recording for 5 seconds (includes last known frame if available). Observe the rack.';
  buttons(); timer = setTimeout(finishRecording,5000);
};
async function history() {
  const response = await fetch(api, {cache:'no-store'});
  if (!response.ok) throw Error('Capture server unavailable');
  const records = await response.json();
  $('history').replaceChildren();
  if (!records.length) $('history').textContent = 'No observations saved yet.';
  for (const record of records) {
    const article = document.createElement('article');
    const label = document.createElement('strong'); label.textContent = `${new Date(record.savedAt).toLocaleString()} · ${record.id} · ${record.frames.length} frame(s)`;
    const note = document.createElement('p'); note.textContent = record.note;
    const detail = document.createElement('details'); const summary = document.createElement('summary'); summary.textContent = 'Frame details';
    const pre = document.createElement('pre'); pre.textContent = record.frames.map(describe).join('\n\n');
    detail.append(summary,pre); article.append(label,note,detail); $('history').append(article);
  }
}
$('form').onsubmit = async event => {
  event.preventDefault();
  const note = $('note').value.trim(); if (!frozen || !note || saving) return;
  saving = true; buttons(); $('save-status').textContent = 'Saving…';
  try {
    const response = await fetch(api, {method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({...frozen,note})});
    const result = await response.json(); if (!response.ok) throw Error(result.error || 'Save failed');
    $('save-status').textContent = `Saved ${result.id}`; $('note').value = ''; frozen = null;
    $('frozen').textContent = 'No capture'; $('frozen-info').textContent = 'Capture another frame to continue.'; $('raw').textContent = '';
    try { await history(); } catch { $('save-status').textContent += ' · history refresh failed'; }
  } catch (error) { $('save-status').textContent = `Not confirmed saved: ${error.message}. Capture and note retained.`; }
  finally { saving = false; buttons(); }
};
history().catch(() => { $('history').textContent = 'Research storage unavailable. Start the server using python3 webmidi/serve.py.'; });
