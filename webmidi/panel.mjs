import { groups, parameters, encodeEdit, encodePatchRecall, encodeToneLoad, decodeFeedback, hex } from "./tone.mjs";
import { loadEngine } from "./shared/engine.mjs";
import { attachControllerInput } from "./shared/controller-input.mjs?v=8";
import { attachManualButton } from "./shared/manual-button.mjs";

const $ = id => document.getElementById(id);
const channel = $("channel");
const noteChannel = $("note-channel");
const noteButton = $("test-note");
const patchMemory = $("patch-memory");
const patchSlot = $("patch-slot");
const clearPatchNames = $("clear-patch-names");
const toneNumber = $("tone-number");
const mode = $("mode");
const outputSelect = $("midi-out");
const inputSelect = $("midi-in");
const useShared = new URLSearchParams(location.search).get("engine") === "shared";
let shared;
if (useShared) {
  $("connect").disabled = true;
  document.body.classList.add("shared-panel");
  document.title = "MKS-70 | Super JX Programmer";
  const titleMark = document.createElement("span");
  titleMark.className = "title-mark";
  titleMark.textContent = "Super JX";
  $("panel-title").replaceChildren(titleMark, " Programmer");
  $("test-panel-links").remove();
  try {
    shared = await loadEngine();
    $("status").textContent = "Shared engine ready. Enable MIDI to find your interface.";
  } catch (error) {
    $("connect").disabled = true;
    $("status").textContent = `Could not load the shared engine. ${error.message}`;
  }
}
const tones = { 1: new Map(), 2: new Map() };
const names = { 1: "", 2: "", patch: "" };
const panel = new Map([...parameters].map(([address, control]) => [address, control.initial]));
const pickup = new Set();
const widgets = new Map();
const selectorButtons = new Map();
const controlCards = new Map();
const pending = new Map();
const messages = [];
let midi;
let controllerInput;
let externalAddresses = new Set();
let output;
let input;
let target = "1";
let active = 0x22;
let highlighted;
let manual;
let timer;
let heldNote;
let patchNames = [];
let patchNamesKey;
let patchRecall;
const pace = 12;
const testNote = 60;
const testVelocity = 96;

const targets = () => target === "both" ? [1, 2] : [Number(target)];
const status = text => { $("status").textContent = text; };
const clamp = value => Math.max(0, Math.min(127, value));
const rackTone = (address, tone) => shared ? shared.tone(address, tone) : tones[tone].get(address);

function log(direction, bytes, note = "") {
  const time = new Date().toLocaleTimeString([], { hour12: false });
  messages.push(`${time}  ${direction}  ${bytes.map(hex).join(" ")}${note ? `  ·  ${note}` : ""}`);
  if (messages.length > 200) messages.shift();
  $("log").textContent = messages.join("\n");
  $("log").scrollTop = $("log").scrollHeight;
}

function updateTestNote() {
  noteButton.disabled = !output;
  noteButton.textContent = heldNote ? "Release C4" : "Hold C4";
  noteButton.setAttribute("aria-pressed", Boolean(heldNote));
}

function releaseTestNote() {
  if (!heldNote) return;
  const { port, channel: originalChannel } = heldNote;
  heldNote = undefined;
  const bytes = [0x80 | (originalChannel - 1), testNote, 0];
  try {
    port.send(bytes);
    log("TX", bytes, `Test note off · channel ${originalChannel}`);
  } catch (error) {
    log("INFO", [], `Test note off failed on channel ${originalChannel}: ${error.message}`);
  }
  updateTestNote();
}

noteButton.addEventListener("click", () => {
  if (heldNote) {
    releaseTestNote();
    return;
  }
  if (!output) return;
  const selectedChannel = Number(noteChannel.value);
  const bytes = [0x90 | (selectedChannel - 1), testNote, testVelocity];
  try {
    output.send(bytes);
    heldNote = { port: output, channel: selectedChannel };
    log("TX", bytes, `Test note on · channel ${selectedChannel}`);
  } catch (error) {
    status(`Could not play the test note: ${error.message}`);
  }
  updateTestNote();
});
noteChannel.addEventListener("change", releaseTestNote);
window.addEventListener("pagehide", releaseTestNote);
document.addEventListener("visibilitychange", () => {
  if (document.hidden) releaseTestNote();
});

function displayValue(control, value) {
  if (!control.options) return String(value);
  return control.options.findLast(option => option.value <= value).label;
}

function updateDisplay() {
  const control = parameters.get(active);
  const current = shared ? shared.engine.panel_position(active) : panel.get(active);
  const selected = targets();
  const values = selected.map(tone => rackTone(active, tone));
  const usePickup = mode.value === "pickup";
  let state = output ? "DIRECT" : "PANEL";
  let hint = output ? "" : "Select a MIDI output to send edits.";
  if (output && usePickup && !control.options) {
    const engineState = shared?.engine.pickup_state(active);
    if (shared ? engineState === 0 : values.some(value => !value)) {
      state = "WAITING";
      hint = shared ? "Recall on the rack for feedback, or initialise a Tone with MANUAL." :
        "Recall on the rack to receive Tone values.";
    } else if (target === "both") {
      state = "RELATIVE";
      hint = "Panel movement adjusts both values by the same amount.";
    } else if (shared ? engineState === 2 : pickup.has(active)) {
      state = "LIVE";
    } else {
      state = "PICKUP";
      const expected = values[0].value;
      hint = current === expected ? "ALIGNED · Move to edit" :
        current < expected ? "MOVE HIGHER →" : "← MOVE LOWER";
    }
  }
  if (output && shared && control.options) {
    state = "STEPPED";
    hint = "Choose a position to apply it.";
  }
  $("display-target").textContent = target === "both" ? "TONE A + B" : `TONE ${target === "1" ? "A" : "B"}`;
  $("display-state").textContent = manual ? manual.action : state;
  $("display-parameter").textContent = `${control.group} · ${control.label}`;
  $("display-values").textContent = [
    `Panel  ${displayValue(control, current)}`,
    ...selected.map((tone, index) => {
      const item = values[index];
      return `${tone === 1 ? "A" : "B"}      ${item ? `${displayValue(control, item.value)} · ${item.origin}` : "—"}`;
    }),
  ].join("\n");
  const tracks = $("display-tracks");
  tracks.replaceChildren();
  $("track-key").hidden = !shared || Boolean(control.options);
  if (shared && highlighted !== active) {
    controlCards.get(highlighted)?.classList.remove("current-control");
    controlCards.get(active)?.classList.add("current-control");
    highlighted = active;
  }
  if (!control.options) {
    for (const item of values) {
      const track = document.createElement("div");
      track.className = "track";
      for (const [kind, value] of [["panel", current], ["tone", item?.value]]) {
        if (value === undefined) continue;
        const marker = document.createElement("span");
        marker.className = `marker ${kind}`;
        marker.style.left = `${value / 127 * 100}%`;
        track.append(marker);
      }
      tracks.append(track);
    }
  }
  $("display-hint").textContent = hint;
  $("display-hint").hidden = !hint;
  const identity = [names.patch, ...selected.map(tone => names[tone])].filter(Boolean).join(" / ");
  $("display-names").textContent = identity;
  $("display-names").hidden = !identity;
}

function updateManual() {
  const button = $("manual");
  button.firstChild.textContent = manual ? "STOP " : "MANUAL ";
  button.lastElementChild.textContent = manual ? `${manual.sent} / 44 sent` : "Apply 44 settings";
  button.disabled = !manual && (!output || target === "both");
  $("init").disabled = Boolean(manual) || !output || target === "both";
  $("manual-help").textContent = target === "both" ? "Select A or B to apply the whole panel." :
    output ? "Applies the panel to the selected Tone’s edit buffer." : "Select a MIDI output to send the panel.";
  $("controls").inert = Boolean(manual);
  $("recall-controls").disabled = !output || Boolean(manual);
}

function cancelSending(reason) {
  clearTimeout(timer);
  timer = undefined;
  pending.clear();
  shared?.engine.stop_pending();
  if (manual) {
    log("INFO", [], `${reason} · ${manual.action} interrupted at ${manual.sent}/44`);
    status(`${reason}. ${manual.action} may have left a partial edit.`);
    manual = undefined;
  }
  updateManual();
}

function forgetFeedback(tone = null, modelUpdated = false) {
  if (shared && !modelUpdated) shared.engine.invalidate_tone(tone ?? 3);
  for (const affected of tone ? [tone] : [1, 2]) {
    tones[affected].clear();
    names[affected] = "";
  }
  if (!tone) names.patch = "";
  if (!tone || targets().includes(tone)) pickup.clear();
}

function patchSlotLabel(slot) {
  return `${"ABCDEFGH"[Math.floor(slot / 8)]}${slot % 8 + 1}`;
}

function patchBankOffset() {
  return patchMemory.value === "cartridge" ? 64 : 0;
}

function renderPatchNames() {
  const offset = patchBankOffset();
  let count = 0;
  for (const option of patchSlot.options) {
    const slot = Number(option.value);
    const name = patchNames[offset + slot];
    option.text = name ? `${patchSlotLabel(slot)} · ${name}` : patchSlotLabel(slot);
    if (name) count++;
  }
  clearPatchNames.disabled = count === 0;
  $("patch-name-status").textContent = input ?
    `${count}/64 named · recall a Patch or send a bank dump.` :
    "Select a MIDI input to receive names from the rack.";
}

function selectPatchNames() {
  const key = input && JSON.stringify(["mks70-patch-names", input.id, channel.value]);
  if (key !== patchNamesKey) {
    patchNamesKey = key;
    patchNames = [];
    if (key) {
      try {
        const saved = JSON.parse(localStorage.getItem(key));
        if (Array.isArray(saved)) patchNames = saved.slice(0, 128).map(name => typeof name === "string" ? name : "");
      } catch {
        // The list still works for this session when storage is unavailable.
      }
    }
  }
  renderPatchNames();
}

function savePatchNames() {
  try {
    if (patchNamesKey) localStorage.setItem(patchNamesKey, JSON.stringify(patchNames));
  } catch {
    // The names remain available for this session.
  }
  renderPatchNames();
}

function rememberPatchName(number, name) {
  if ((patchNames[number] ?? "") === name) return;
  patchNames[number] = name;
  savePatchNames();
}

function sendRecall(bytes, label, tone = null) {
  if (!output || manual) return;
  cancelSending("Recall requested");
  releaseTestNote();
  try {
    output.send(bytes);
    if (!tone) {
      const now = performance.now();
      // Skip the fallback if two recalls overlap. PGR can still identify the slot.
      patchRecall = { number: patchRecall?.until > now ? null : bytes[1], until: now + 1000 };
    }
    forgetFeedback(tone);
    log("TX", bytes, label);
    status(`${label} sent · check the rack or MIDI input for confirmation.`);
  } catch (error) {
    status(`Could not send recall: ${error.message}`);
  }
  updateDisplay();
}

$("recall-patch").addEventListener("click", () => {
  const slot = Number(patchSlot.value);
  const bytes = shared ? shared.recall(slot + patchBankOffset()) :
    encodePatchRecall(Number(channel.value), patchMemory.value, slot);
  sendRecall(bytes, `Recall ${patchMemory.value} Patch ${patchSlot.selectedOptions[0].text}`);
});
patchMemory.addEventListener("change", renderPatchNames);
clearPatchNames.addEventListener("click", () => {
  const offset = patchBankOffset();
  for (let slot = 0; slot < 64; slot++) delete patchNames[offset + slot];
  savePatchNames();
});
for (const [id, tone, label] of [["load-tone-a", 1, "A"], ["load-tone-b", 2, "B"]]) {
  $(id).addEventListener("click", () => {
    const number = Number(toneNumber.value);
    const bytes = shared ? shared.loadTone(tone, number) : encodeToneLoad(Number(channel.value), tone, number);
    sendRecall(bytes, `Load Tone ${label} · ${number}`, tone);
  });
}

function send({ tone, address, value }) {
  const bytes = encodeEdit(Number(channel.value), tone, address, value);
  output.send(bytes);
  tones[tone].set(address, { value, origin: "Sent" });
  log("TX", bytes, `${tone === 1 ? "A" : "B"} · ${parameters.get(address).label}`);
}

function sendNext() {
  timer = undefined;
  if (!output) return;
  if (shared) {
    sendSharedNext();
    return;
  }
  try {
    if (manual) {
      send(manual.edits[manual.sent]);
      manual.sent++;
      if (manual.sent === manual.edits.length) {
        const toneName = manual.tone === 1 ? "A" : "B";
        status(`${manual.action} sent 44 edits to Tone ${toneName}.`);
        manual = undefined;
      }
    } else if (pending.size) {
      const [address, edits] = pending.entries().next().value;
      pending.delete(address);
      for (const edit of edits) send(edit);
    }
    updateManual();
    updateDisplay();
    // Keep this interval even after the last write so a fresh input event cannot burst.
    if (manual || pending.size) timer = setTimeout(sendNext, pace);
    else timer = setTimeout(() => {
      timer = undefined;
      if (manual || pending.size) sendNext();
    }, pace);
  } catch (error) {
    cancelSending("MIDI send failed");
    status(`MIDI send failed: ${error.message}`);
    forgetFeedback();
    updateDisplay();
  }
}

function sendSharedNext() {
  const frames = shared.prepare(performance.now());
  if (frames.length) {
    let sent = 0;
    try {
      for (const bytes of frames) {
        output.send(bytes);
        sent++;
        log("TX", bytes, `${bytes[6] === 1 ? "A" : "B"} · ${parameters.get(bytes[7]).label}`);
      }
      shared.engine.complete_edits(sent);
      if (manual) {
        manual.sent = shared.engine.manual_progress();
        if (!shared.engine.manual_active()) {
          status(`${manual.action} sent 44 edits to Tone ${manual.tone === 1 ? "A" : "B"}.`);
          manual = undefined;
        }
      }
    } catch (error) {
      const partial = sent > 0 || manual?.sent > 0;
      shared.engine.complete_edits(sent);
      cancelSending("MIDI send failed");
      status(`MIDI send failed: ${error.message}${partial ? " The rack may have a partial edit." : ""}`);
      forgetFeedback();
    }
    updateManual();
    updateDisplay();
  }
  if (shared.engine.has_pending()) timer = setTimeout(sendNext, frames.length ? pace : 1);
}

function enqueue(address, edits) {
  pending.set(address, edits);
  if (timer === undefined) sendNext();
}

function editPanel(address, value, baseline = false) {
  const previous = panel.get(address);
  panel.set(address, value);
  active = address;
  const control = parameters.get(address);
  if (shared) {
    if (output && !manual && !baseline) {
      shared.engine.move_control(address, value);
      if (timer === undefined) sendNext();
    } else {
      shared.engine.initialise_position(address, value);
    }
  } else if (output && !manual) {
    const selected = targets();
    if (mode.value === "direct" || control.options) {
      enqueue(address, selected.map(tone => ({ tone, address, value })));
    } else if (target === "both") {
      const waiting = pending.get(address);
      const base = selected.map(tone =>
        waiting?.find(edit => edit.tone === tone)?.value ?? tones[tone].get(address)?.value);
      if (base.every(v => v !== undefined)) {
        enqueue(address, selected.map((tone, index) => ({
          tone, address, value: clamp(base[index] + value - previous),
        })));
      }
    } else {
      const tone = selected[0];
      const current = tones[tone].get(address)?.value;
      if (current !== undefined) {
        if (pickup.has(address) || previous === current) {
          pickup.add(address);
          enqueue(address, [{ tone, address, value }]);
        } else if (Math.min(previous, value) <= current && current <= Math.max(previous, value)) {
          pickup.add(address);
        }
      }
    }
  }
  updateDisplay();
}

function showPosition(address, position) {
  const { range, value, dial } = widgets.get(address);
  range.value = position;
  value.textContent = position;
  if (dial) dial.style.setProperty("--dial-angle", `${position / 127 * 260 - 130}deg`);
}

function showChoice(address, position) {
  for (const [value, button] of selectorButtons.get(address)) {
    button.setAttribute("aria-pressed", value === position);
  }
}

function receive(event) {
  const bytes = Array.from(event.data);
  if (bytes[0] !== 0xF0) return;
  const result = shared ? shared.receive(bytes) : decodeFeedback(bytes, Number(channel.value));
  log("RX", bytes, result?.kind ?? "unrecognised SysEx");
  if (!result) return;
  if (result.kind === "stored patch") {
    rememberPatchName(result.number, result.name);
    return;
  }
  if (result.kind === "recall") {
    if (!result.tone) patchRecall = { number: result.number, until: performance.now() + 1000 };
    if (!shared || (manual && !shared.engine.manual_active())) cancelSending("Rack recall");
    forgetFeedback(result.tone, Boolean(shared));
  }
  if (result.kind === "patch") {
    names.patch = result.name;
    if (patchRecall?.until > performance.now() && patchRecall.number !== null) {
      rememberPatchName(patchRecall.number, result.name);
    }
    patchRecall = undefined;
  }
  if (result.kind === "snapshot") {
    if (!shared || (manual && !shared.engine.manual_active())) cancelSending("Rack Tone snapshot");
    tones[result.tone].clear();
    names[result.tone] = result.name;
    pickup.clear();
  }
  for (const [address, value] of result.edits ?? []) {
    const previous = tones[result.tone].get(address);
    if (previous?.value !== value) {
      if (targets().includes(result.tone)) pickup.delete(address);
      const queued = pending.get(address);
      if (mode.value === "pickup" && queued?.some(edit => edit.tone === result.tone)) {
        pending.delete(address);
      }
    }
    tones[result.tone].set(address, { value, origin: "Rack" });
  }
  updateDisplay();
}

function selectPorts() {
  const nextOutput = midi.outputs.get(outputSelect.value);
  const nextInput = midi.inputs.get(inputSelect.value);
  if (nextOutput !== output) releaseTestNote();
  if (nextOutput !== output || nextInput !== input) {
    cancelSending("MIDI port changed");
    forgetFeedback();
    patchRecall = undefined;
  }
  if (input) input.onmidimessage = null;
  output = nextOutput;
  input = nextInput;
  if (input) input.onmidimessage = receive;
  selectPatchNames();
  status(output ? `Ready · ${output.name || "MIDI output"} · channel ${channel.value}` :
    "Select a MIDI output. The panel also works offline.");
  updateManual();
  updateTestNote();
  updateDisplay();
}

function refreshPorts() {
  for (const [select, ports, placeholder] of [
    [outputSelect, midi.outputs, "Select interface output"],
    [inputSelect, midi.inputs, "No feedback"],
  ]) {
    const previous = select.value;
    select.replaceChildren(new Option(placeholder, ""));
    for (const port of ports.values()) {
      if (port.state === "connected") select.add(new Option(port.name || port.id, port.id));
    }
    if ([...select.options].some(option => option.value === previous)) select.value = previous;
  }
  controllerInput?.refresh(midi);
  selectPorts();
}

$("connect").addEventListener("click", async () => {
  if (!navigator.requestMIDIAccess) {
    status("Web MIDI is unavailable here. Open this localhost URL in desktop Chrome or Edge.");
    return;
  }
  $("connect").disabled = true;
  try {
    midi = await navigator.requestMIDIAccess({ sysex: true });
    if (!midi.sysexEnabled) throw new Error("SysEx permission was not granted.");
    midi.addEventListener("statechange", refreshPorts);
    $("connect").textContent = "MIDI enabled";
    refreshPorts();
  } catch (error) {
    status(`Could not enable Web MIDI: ${error.message}`);
    $("connect").disabled = false;
  }
});

for (const select of [outputSelect, inputSelect]) select.addEventListener("change", selectPorts);
channel.addEventListener("change", () => {
  cancelSending("Control channel changed");
  forgetFeedback();
  shared?.engine.reset_link(Number(channel.value));
  patchRecall = undefined;
  if (midi) selectPorts();
  else updateDisplay();
});
mode.addEventListener("change", () => {
  cancelSending("Edit mode changed");
  pickup.clear();
  shared?.engine.direct_mode(mode.value === "direct");
  updateDisplay();
});
$("target").addEventListener("change", event => selectTarget(event.target.value));
function selectTarget(selection) {
  target = selection;
  if (!manual) cancelSending("Edit target changed");
  pickup.clear();
  shared?.engine.select_target(target === "both" ? 3 : Number(target));
  updateManual();
  updateDisplay();
}
function activateManual() {
  if (manual) {
    cancelSending("Stopped");
    updateDisplay();
    return;
  }
  applyPanel("MANUAL");
}

function applyPanel(action) {
  if (manual || !output || target === "both") return;
  pending.clear();
  if (action === "INIT") {
    controllerInput?.resetTracking();
    for (const [address, control] of parameters) {
      const position = control.initial;
      panel.set(address, position);
      if (control.options) showChoice(address, position);
      else showPosition(address, position);
      shared?.engine.initialise_position(address, position);
    }
  }
  const tone = Number(target);
  if (shared && !shared.engine.start_manual()) return;
  manual = { action, tone, sent: 0 };
  if (!shared) manual.edits = [...panel].map(([address, value]) => ({ tone, address, value }));
  pickup.clear();
  updateManual();
  updateDisplay();
  status(`Applying ${action === "INIT" ? "default" : "panel"} settings to Tone ${tone === 1 ? "A" : "B"}…`);
  if (timer === undefined) sendNext();
}
$("manual").addEventListener("click", () => {
  if (!shared) activateManual();
});
$("init").addEventListener("click", () => applyPanel("INIT"));
$("clear-log").addEventListener("click", () => {
  messages.length = 0;
  $("log").textContent = "";
});

for (let number = 1; number <= 16; number++) {
  channel.add(new Option(number, number));
  noteChannel.add(new Option(number, number));
}
for (let slot = 0; slot < 64; slot++) {
  patchSlot.add(new Option(patchSlotLabel(slot), slot));
}
for (const [label, first] of [["Writable · 1–50", 1], ["Factory · 51–100", 51]]) {
  const group = document.createElement("optgroup");
  group.label = label;
  for (let number = first; number < first + 50; number++) group.append(new Option(number, number));
  toneNumber.append(group);
}

for (const [group, controls] of groups) {
  const section = document.createElement("section");
  section.className = "control-group";
  const title = document.createElement("h2");
  title.textContent = group;
  const grid = document.createElement("div");
  grid.className = "group-controls";
  for (const control of controls) {
    const { address, label, options, type, initial } = control;
    control.group = group;
    const wrapper = document.createElement(options ? "fieldset" : "div");
    wrapper.dataset.address = hex(address);
    wrapper.className = `control ${type}`;
    controlCards.set(address, wrapper);
    const heading = document.createElement(options ? "legend" : "label");
    heading.textContent = label;
    wrapper.append(heading);
    wrapper.addEventListener("focusin", () => {
      active = address;
      updateDisplay();
    });
    if (options) {
      const buttons = document.createElement("div");
      buttons.className = "options";
      const choices = new Map();
      for (const choice of options) {
        const button = document.createElement("button");
        button.textContent = choice.label;
        button.setAttribute("aria-pressed", choice.value === initial);
        button.addEventListener("click", () => {
          showChoice(address, choice.value);
          editPanel(address, choice.value);
        });
        choices.set(choice.value, button);
        buttons.append(button);
      }
      selectorButtons.set(address, choices);
      wrapper.append(buttons);
    } else {
      const range = document.createElement("input");
      range.id = `tone-${hex(address)}`;
      range.type = "range";
      range.min = 0;
      range.max = 127;
      range.value = initial;
      range.setAttribute("aria-label", `${group} ${label}`);
      heading.htmlFor = range.id;
      const value = document.createElement("output");
      value.htmlFor = range.id;
      let dial;
      if (shared && type === "pot") {
        dial = document.createElement("span");
        dial.className = "dial";
        dial.setAttribute("aria-hidden", "true");
        dial.append(document.createElement("i"));
        wrapper.append(dial);
      }
      range.addEventListener("input", () => {
        const position = range.valueAsNumber;
        showPosition(address, position);
        editPanel(address, position);
      });
      widgets.set(address, { range, value, dial });
      showPosition(address, initial);
      wrapper.append(range, value);
    }
    grid.append(wrapper);
  }
  section.append(title, grid);
  $("controls").append(section);
}
if (shared) {
  const startupChannel = 3;
  channel.value = noteChannel.value = String(startupChannel);
  mode.value = "direct";
  shared.engine.reset_link(startupChannel);
  shared.engine.direct_mode(true);
  $("connect").disabled = false;
  for (const id of ["panel-indicators", "controller-input", "brightness-settings"]) $(id).hidden = false;
  controllerInput = attachControllerInput({
    groups,
    ready(name) {
      log("INFO", [], `Launch Control input open · ${name}`);
    },
    report(bytes, description) {
      log("LC RX", bytes, description);
    },
    tap(pad) {
      if (pad === 1) {
        const next = { 1: "2", 2: "both", both: "1" }[target];
        $("target").querySelector(`input[value="${next}"]`).checked = true;
        selectTarget(next);
        return;
      }
      if (manual) return;
      if (pad === 4) {
        if (target === "both") status("Select Tone A or B to send MANUAL.");
        else activateManual();
        return;
      }
      const address = [null, null, 0x1A, 0x1B, null, 0x21, 0x28, 0x2B, 0x2C][pad];
      selectorButtons.get(address).get(shared.engine.next_choice(address)).click();
    },
    move(address, position, baseline) {
      if (manual) return false;
      showPosition(address, position);
      editPanel(address, position, baseline);
      return true;
    },
    nudge(address, delta) {
      if (manual) return;
      if (!output) {
        const position = clamp(panel.get(address) + delta);
        showPosition(address, position);
        editPanel(address, position);
        return;
      }
      active = address;
      if (shared.engine.nudge_control(address, delta)) {
        const position = shared.engine.panel_position(address);
        panel.set(address, position);
        showPosition(address, position);
        if (timer === undefined) sendNext();
      }
      updateDisplay();
    },
    assign(addresses, relative) {
      for (const address of new Set([...externalAddresses, ...addresses])) {
        widgets.get(address).range.disabled = !relative && addresses.has(address);
        shared.engine.initialise_position(address, panel.get(address));
      }
      externalAddresses = addresses;
      updateDisplay();
    },
  });
  const tickButton = attachManualButton($("manual"), shared.engine, activateManual,
    () => status("MANUAL long press has no assigned action."));
  const brightness = $("led-brightness");
  const setLight = (id, level) => $(id).style.setProperty("--led-level", `${level}%`);
  setInterval(() => {
    tickButton();
    const level = Number(brightness.value);
    const activity = !output ? 0 : manual ? 3 : shared.engine.pickup_state(active) === 0 ? 2 : 1;
    setLight("led-a", targets().includes(1) ? level : 0);
    setLight("led-b", targets().includes(2) ? level : 0);
    setLight("led-activity", shared.engine.indicator_level(activity, level, performance.now()));
  }, 25);
}
updateManual();
updateDisplay();
