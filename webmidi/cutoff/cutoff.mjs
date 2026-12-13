import { hex } from "../tone.mjs";

const $ = id => document.getElementById(id);
const fader = $("cutoff");
const sendNote = $("test-note");
const targetSelector = $("target");
const noteChannel = $("note-channel");
const channel = $("channel");
const status = $("status");
const outputSelect = $("midi-out");
const inputSelect = $("midi-in");
const seedA = $("seed-a");
const seedB = $("seed-b");
const logView = $("log");
let engine;
let midi;
let input;
let output;
let target = 1;
let heldNote;
const entries = [];

for (let number = 1; number <= 16; number++) {
  channel.add(new Option(number, number));
  noteChannel.add(new Option(number, number));
}

function log(direction, bytes) {
  entries.push(`${direction}  ${Array.from(bytes, hex).join(" ")}`);
  if (entries.length > 100) entries.shift();
  logView.textContent = entries.join("\n");
  logView.scrollTop = logView.scrollHeight;
}

function render() {
  const position = engine.cutoff_position();
  const pickup = engine.pickup_state();
  $("fader-value").value = position;
  $("display-target").textContent = ["", "TONE A", "TONE B", "TONE A + B"][target];
  $("display-state").textContent = ["WAITING", "PICKUP", "LIVE", "RELATIVE"][pickup];

  for (const [index, id] of ["tone-a", "tone-b"].entries()) {
    const row = $(id);
    const value = engine.tone_value(index);
    const source = engine.tone_source(index);
    row.hidden = !(target & (1 << index));
    row.querySelector(".tone-value").textContent = source ? `${value} · ${source === 1 ? "Sent" : "Rack"}` : "Unknown";
    row.querySelector(".panel").style.left = `${position / 127 * 100}%`;
    const marker = row.querySelector(".tone");
    marker.hidden = !source;
    marker.style.left = `${value / 127 * 100}%`;
  }

  let hint = "Recall a Patch on the rack or send a starting value.";
  if (pickup === 1) {
    const goal = engine.tone_value(target - 1);
    hint = position === goal ? "Aligned · Move to edit" : position < goal ? "Move fader higher →" : "← Move fader lower";
  }
  if (pickup === 2) hint = "Cutoff follows the fader.";
  if (pickup === 3) hint = "Fader movement shifts both cutoffs.";
  $("display-hint").textContent = hint;
  seedA.disabled = seedB.disabled = sendNote.disabled = !output;
  sendNote.textContent = heldNote ? "Release C4" : "Hold C4";
  sendNote.setAttribute("aria-pressed", Boolean(heldNote));
}

function flush() {
  if (!output) return;
  const count = engine.prepare_edits(performance.now());
  if (!count) return;
  const bytes = new Uint8Array(engine.memory.buffer, engine.edit_bytes(), count * 10);
  let sent = 0;
  try {
    while (sent < count) {
      const frame = bytes.slice(sent * 10, (sent + 1) * 10);
      output.send(frame);
      sent++;
      log("TX", frame);
    }
  } catch (error) {
    status.textContent = `MIDI send stopped. Refresh cutoff values before continuing. ${error.message}`;
  }
  engine.complete_edits(sent);
  render();
}

function receive(event) {
  const bytes = event.data;
  if (bytes[0] !== 0xF0) return;
  log("RX", bytes);
  if (bytes.length > 128) return;
  new Uint8Array(engine.memory.buffer, engine.midi_input(), bytes.length).set(bytes);
  if (engine.receive_midi(bytes.length)) render();
}

function releaseNote() {
  if (!heldNote) return;
  const { port, index } = heldNote;
  heldNote = undefined;
  try {
    const bytes = [0x80 | index, 60, 0];
    port.send(bytes);
    log("TX", bytes);
  } catch (error) {
    status.textContent = `Could not release C4. ${error.message}`;
  }
  render();
}

function selectPorts() {
  const nextInput = midi.inputs.get(inputSelect.value);
  const nextOutput = midi.outputs.get(outputSelect.value);
  if (nextOutput !== output) releaseNote();
  if (nextInput !== input || nextOutput !== output) engine.reset_link(Number(channel.value));
  if (input) input.onmidimessage = null;
  input = nextInput;
  output = nextOutput;
  if (input) input.onmidimessage = receive;
  status.textContent = output ? input ? "MIDI ready · Recall a Patch on the rack for cutoff values." :
    "MIDI output ready · Use the test section to establish starting values." :
    "Select a MIDI output to send edits.";
  render();
}

function refreshPorts() {
  for (const [select, ports, prompt] of [
    [outputSelect, midi.outputs, "Select interface output"],
    [inputSelect, midi.inputs, "No feedback"],
  ]) {
    const previous = select.value;
    select.replaceChildren(new Option(prompt, ""));
    for (const port of ports.values()) {
      if (port.state === "connected") select.add(new Option(port.name || port.id, port.id));
    }
    if ([...select.options].some(option => option.value === previous)) select.value = previous;
  }
  selectPorts();
}

$("connect").addEventListener("click", async event => {
  const button = event.currentTarget;
  button.disabled = true;
  try {
    if (!navigator.requestMIDIAccess) throw new Error("Open this localhost page in Chrome or Edge.");
    midi = await navigator.requestMIDIAccess({ sysex: true });
    if (!midi.sysexEnabled) throw new Error("Allow SysEx access to send cutoff edits.");
    refreshPorts();
    midi.addEventListener("statechange", refreshPorts);
    button.textContent = "MIDI enabled";
  } catch (error) {
    status.textContent = error.message;
    button.disabled = false;
  }
});

for (const select of [inputSelect, outputSelect]) select.addEventListener("change", selectPorts);
channel.addEventListener("change", () => {
  engine.reset_link(Number(channel.value));
  render();
});
targetSelector.addEventListener("change", event => {
  target = Number(event.target.value);
  engine.select_target(target);
  render();
});
fader.addEventListener("input", () => {
  engine.move_cutoff(Number(fader.value));
  render();
  flush();
});
for (const [button, tone] of [[seedA, 1], [seedB, 2]]) {
  button.addEventListener("click", () => {
    engine.seed_cutoff(tone);
    flush();
  });
}
sendNote.addEventListener("click", () => {
  if (heldNote) {
    releaseNote();
    return;
  }
  if (!output) return;
  const index = Number(noteChannel.value) - 1;
  try {
    const bytes = [0x90 | index, 60, 96];
    output.send(bytes);
    heldNote = { port: output, index };
    log("TX", bytes);
    render();
  } catch (error) {
    status.textContent = `Could not play C4. ${error.message}`;
  }
});
noteChannel.addEventListener("change", releaseNote);
window.addEventListener("pagehide", releaseNote);
document.addEventListener("visibilitychange", () => {
  if (document.hidden) releaseNote();
});
$("clear-log").addEventListener("click", () => {
  entries.length = 0;
  logView.textContent = "";
});

try {
  const response = await fetch(new URL("engine.wasm", import.meta.url), { cache: "no-cache" });
  if (!response.ok) throw new Error(`WebAssembly file returned HTTP ${response.status}.`);
  const { instance } = await WebAssembly.instantiate(await response.arrayBuffer());
  engine = instance.exports;
  status.textContent = "Enable Web MIDI to connect your interface.";
  $("connect").disabled = fader.disabled = targetSelector.disabled = false;
  render();
  setInterval(flush, 6);
} catch (error) {
  status.textContent = `Unable to load the cutoff engine. ${error.message}`;
}
