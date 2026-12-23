import { groups, parameters, encodeEdit, encodePatchEdit, encodePatchRecall, encodeToneLoad,
  decodeFeedback, hex, patchBalanceAddress, keyModeAddress, keyModeExtensionAddress } from "./tone.mjs?v=2";
import { loadEngine } from "./shared/engine.mjs";
import { attachControllerInput } from "./shared/controller-input.mjs?v=8";
import { attachManualButton } from "./shared/manual-button.mjs";
import { createWriteDemo } from "./write-demo.mjs";
import { attachRemoteDisplay } from "./display-echo.mjs?v=1";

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
const remoteDisplay = attachRemoteDisplay({
  screen: $("remote-display-screen"), status: $("remote-display-status"),
  channelLabel: $("remote-display-channel"), updated: $("remote-display-updated"),
});
const query = new URLSearchParams(location.search);
const charcoal = query.get("theme") === "charcoal";
const useShared = charcoal || query.get("engine") === "shared";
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
  if (charcoal) {
    document.body.classList.add("charcoal-panel");
    $("panel-theme").href = "./?engine=shared";
    $("panel-theme").textContent = "Classic panel";
  }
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
let browseMode;
let browseSlot;
let encoderAngle = 0;
let valueAngle = 0;
let parameterPage;
let parameterIndex = 0;
let stagedKeyMode;
let parameterError = "";
const patchValues = new Map();
const fineTuneAddress = 0x14;
const keyModes = ["Dual", "Split", "Whole A", "Whole B"];
const keyModeNames = [...keyModes, "X-Fade", "T-Voice"];
const demo = { balance: 64, keyMode: 0, fineTune: { 1: 64, 2: 64 } };
const recalled = new Map();
const browseButtons = [...document.querySelectorAll("[data-browse]")];
const parameterButtons = [...document.querySelectorAll("[data-parameter-page]")];
const browsePush = $("browse-push");
const valuePush = $("value-push");
const writeDemo = createWriteDemo({
  refresh: renderBrowse,
  patchSlotLabel,
  sourceName: source => names[source],
  patchName: (memory, slot) => patchNames[(memory === "cartridge" ? 64 : 0) + slot],
  initialSlot(source, memory) {
    if (source === "patch") {
      const current = recalled.get("patch")?.slot;
      const offset = memory === "cartridge" ? 64 : 0;
      return current !== undefined && (current & 64) === offset ? current % 64 : 0;
    }
    const current = recalled.get(Number(source))?.slot;
    return memory === "internal" && current >= 1 && current <= 50 ? current - 1 : 0;
  },
});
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
  if (parameterPage) renderParameterEdit();
}

function updateManual() {
  const button = $("manual");
  button.firstChild.textContent = manual ? "STOP " : "MANUAL ";
  button.lastElementChild.textContent = manual ? `${manual.sent} / 44 sent` : "Apply panel";
  button.disabled = !manual && (!output || target === "both");
  $("init").disabled = Boolean(manual) || !output || target === "both";
  $("manual-help").textContent = target === "both" ? "Select A or B to apply the whole panel." :
    output ? "Applies the panel to the selected Tone’s edit buffer." : "Select a MIDI output to send the panel.";
  $("controls").inert = Boolean(manual);
  $("recall-controls").disabled = !output || Boolean(manual);
  updateBrowseLoad();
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
    recalled.delete(affected);
  }
  if (!tone) {
    names.patch = "";
    recalled.delete("patch");
    patchValues.clear();
    stagedKeyMode = undefined;
  }
  parameterError = "";
  if (!tone || targets().includes(tone)) pickup.clear();
}

function patchSlotLabel(slot) {
  return `${"ABCDEFGH"[Math.floor(slot / 8)]}${slot % 8 + 1}`;
}

function patchBankOffset() {
  return patchMemory.value === "cartridge" ? 64 : 0;
}

function browseStart() {
  const current = recalled.get(browseMode)?.slot;
  if (browseMode !== "patch") return current ?? Number(toneNumber.value);
  return current !== undefined && (current & 64) === patchBankOffset() ?
    current % 64 : Number(patchSlot.value);
}

function updateBrowseLoad() {
  if (writeDemo.active) return;
  browsePush.setAttribute("aria-disabled", !browseMode || !output || Boolean(manual));
  if (parameterPage) return;
  $("browse-help").textContent = !output ? "Select a MIDI output to load." :
    manual ? "Wait for the panel send to finish." : "Scroll the knob or use ← / →. Push to load.";
}

function renderBrowse() {
  const writing = writeDemo.active;
  const usingMenu = Boolean(browseMode || parameterPage || writing);
  $("edit-display").hidden = usingMenu;
  $("recall-display").hidden = !browseMode;
  $("parameter-display").hidden = !parameterPage;
  $("oled").classList.toggle("is-browsing", usingMenu);
  $("browse-back").disabled = !usingMenu;
  $("browse-help").hidden = !usingMenu;
  browsePush.textContent = parameterPage || writing ? "BROWSE" : "LOAD";
  browsePush.setAttribute("aria-label", writing ? "Push BROWSE to review destination" :
    parameterPage ? "Browse parameters" : "Push encoder to load");
  valuePush.setAttribute("aria-label", writing ? "Push VALUE to confirm practice overwrite" : "Push VALUE to apply");
  $("patch-memory-setting").hidden = writing || (browseMode !== "patch" && !$("direct-recall").open);
  for (const button of browseButtons) {
    button.setAttribute("aria-pressed", button.dataset.browse === String(browseMode));
  }
  for (const button of parameterButtons) {
    button.setAttribute("aria-pressed", button.dataset.parameterPage === parameterPage);
  }
  updateBrowseLoad();
  $("browse-prev").disabled = parameterPage ? parameterIndex === 0 :
    !browseMode || browseSlot === (browseMode === "patch" ? 0 : 1);
  $("browse-next").disabled = parameterPage ? parameterPage !== "patch" || parameterIndex === 1 :
    !browseMode || browseSlot === (browseMode === "patch" ? 63 : 100);
  renderParameterEdit();
  writeDemo.render();
  if (writing) {
    $("browse-prev").disabled = !writeDemo.canTurn(-1);
    $("browse-next").disabled = !writeDemo.canTurn(1);
    browsePush.setAttribute("aria-disabled", !writeDemo.choosing);
    valuePush.setAttribute("aria-disabled", !writeDemo.confirming);
    valuePush.toggleAttribute("data-staged", writeDemo.confirming);
    return;
  }
  if (!browseMode) return;

  const patch = browseMode === "patch";
  const modeLabel = patch ? "PATCH" : browseMode === 1 ? "TONE A" : "TONE B";
  const bank = patch ? patchMemory.value : browseSlot <= 50 ? "writable" : "factory";
  const current = recalled.get(browseMode);
  const currentSlot = current && (patch ? patchSlotLabel(current.slot % 64) : current.slot);
  const otherBank = patch && current && (current.slot & 64) !== patchBankOffset();
  $("recall-title").textContent = `${modeLabel} / ${bank.toUpperCase()}`;
  $("recall-current").textContent = current ?
    `${current.confirmed ? "LOADED" : "SENT"} ${otherBank ? (current.slot < 64 ? "INT " : "CART ") : ""}${currentSlot}` :
    "CURRENT —";

  const first = patch ? Math.max(0, Math.min(61, browseSlot - 1)) :
    Math.max(1, Math.min(98, browseSlot - 1));
  const rows = [];
  for (let slot = first; slot < first + 3; slot++) {
    const label = patch ? patchSlotLabel(slot) : String(slot).padStart(2, "0");
    const name = patch ? patchNames[patchBankOffset() + slot] :
      current?.confirmed && current.slot === slot ? names[browseMode] : "";
    const row = document.createElement("li");
    const number = document.createElement("span");
    const title = document.createElement("span");
    number.textContent = label;
    title.textContent = name ?? "";
    row.append(number, title);
    if (slot === browseSlot) {
      row.setAttribute("aria-current", "true");
      const highlight = `${modeLabel} ${label}${name ? ` · ${name}` : ""}`;
      if ($("recall-highlight").textContent !== highlight) $("recall-highlight").textContent = highlight;
    }
    rows.push(row);
  }
  $("recall-list").replaceChildren(...rows);
}

function turnBrowse(delta) {
  if (writeDemo.active) {
    encoderAngle += writeDemo.turn(delta) * 18;
  } else if (parameterPage === "patch") {
    const next = Math.max(0, Math.min(1, parameterIndex + delta));
    if (next === parameterIndex) return;
    encoderAngle += (next - parameterIndex) * 18;
    parameterIndex = next;
    stagedKeyMode = undefined;
    parameterError = "";
  } else if (browseMode) {
    const next = browseMode === "patch" ? Math.max(0, Math.min(63, browseSlot + delta)) :
      Math.max(1, Math.min(100, browseSlot + delta));
    encoderAngle += (next - browseSlot) * 18;
    browseSlot = next;
  } else return;
  browsePush.style.setProperty("--encoder-angle", `${encoderAngle}deg`);
  renderBrowse();
}

for (const button of browseButtons) {
  button.addEventListener("click", () => {
    writeDemo.close();
    closeParameterEdit();
    browseMode = button.dataset.browse === "patch" ? "patch" : Number(button.dataset.browse);
    browseSlot = browseStart();
    renderBrowse();
    browsePush.focus();
  });
}
for (const button of parameterButtons) {
  button.addEventListener("click", () => {
    writeDemo.close();
    browseMode = undefined;
    closeParameterEdit();
    parameterPage = button.dataset.parameterPage;
    parameterIndex = 0;
    renderBrowse();
    (parameterPage === "patch" ? browsePush : valuePush).focus();
  });
}
$("write").addEventListener("click", () => {
  if (writeDemo.active) {
    writeDemo.close();
    renderBrowse();
    return;
  }
  const source = parameterPage === "tone" && target !== "both" ? target :
    typeof browseMode === "number" ? String(browseMode) : "patch";
  browseMode = undefined;
  closeParameterEdit();
  writeDemo.open(source, patchMemory.value);
  browsePush.focus();
});
$("browse-back").addEventListener("click", () => {
  if (writeDemo.active) {
    writeDemo.back();
    (writeDemo.active ? browsePush : $("write")).focus();
    return;
  }
  const openButton = parameterPage ? parameterButtons.find(button => button.dataset.parameterPage === parameterPage) :
    browseButtons.find(button => button.dataset.browse === String(browseMode));
  browseMode = undefined;
  closeParameterEdit();
  renderBrowse();
  openButton?.focus();
});
$("browse-prev").addEventListener("click", () => turnBrowse(-1));
$("browse-next").addEventListener("click", () => turnBrowse(1));
browsePush.addEventListener("wheel", event => {
  if ((!browseMode && parameterPage !== "patch" && !writeDemo.choosing) || !event.deltaY || event.ctrlKey) return;
  event.preventDefault();
  turnBrowse(Math.sign(event.deltaY));
}, { passive: false });
$("display-console").addEventListener("keydown", event => {
  if ((!browseMode && !parameterPage && !writeDemo.active) || event.target === patchMemory) return;
  if (event.key === "Escape") {
    event.preventDefault();
    $("browse-back").click();
    return;
  }
  if (event.target === valuePush) {
    const delta = { ArrowDown: 1, ArrowRight: 1, ArrowUp: -1, ArrowLeft: -1 }[event.key];
    if (delta) {
      event.preventDefault();
      turnValue(delta);
    } else if (event.key === "Enter" && event.repeat) event.preventDefault();
    return;
  }
  if (event.target !== browsePush) return;
  const jump = browseMode === "patch" || (writeDemo.active && writeDemo.patch) ? 8 : 10;
  const delta = { ArrowDown: 1, ArrowRight: 1, ArrowUp: -1, ArrowLeft: -1,
    PageDown: jump, PageUp: -jump, Home: -100, End: 100 }[event.key];
  if (delta) {
    event.preventDefault();
    turnBrowse(delta);
  } else if (event.key === "Enter" && event.repeat) {
    event.preventDefault();
  }
});
browsePush.addEventListener("click", () => {
  if (writeDemo.choosing) {
    writeDemo.review();
    valuePush.focus();
    return;
  }
  if (!browseMode || !output || manual) return;
  if (browseMode === "patch") recallPatch(browseSlot);
  else recallTone(browseMode, browseSlot);
});
$("direct-recall").addEventListener("toggle", renderBrowse);

function closeParameterEdit() {
  parameterPage = undefined;
  stagedKeyMode = undefined;
  parameterError = "";
}

function currentParameterValues() {
  const tone = Number(target);
  if (!output) return {
    balance: { value: demo.balance, origin: "Demo" },
    keyMode: { value: demo.keyMode, origin: "Demo" },
    fineTune: target === "both" ? undefined : { value: demo.fineTune[tone], origin: "Demo" },
  };
  const base = patchValues.get(keyModeAddress);
  const extension = patchValues.get(keyModeExtensionAddress);
  let keyMode;
  if (base && extension) {
    let value;
    if (extension.value === 0 && base.value < keyModes.length) value = base.value;
    else if (base.value === 0 && [1, 2].includes(extension.value)) value = keyModes.length - 1 + extension.value;
    if (value !== undefined) {
      keyMode = { value, origin: base.origin === "Rack" && extension.origin === "Rack" ? "Rack" : "Sent" };
    }
  }
  return {
    balance: patchValues.get(patchBalanceAddress),
    keyMode,
    fineTune: target === "both" ? undefined : rackTone(fineTuneAddress, tone),
  };
}

function renderParameterEdit() {
  const { balance, keyMode, fineTune } = currentParameterValues();
  const isTone = parameterPage === "tone";
  const editingKey = parameterPage === "patch" && parameterIndex === 1;
  const current = isTone ? fineTune : editingKey ? keyMode : balance;
  const canTurn = Boolean(parameterPage) && !manual && (editingKey || Boolean(current));
  const canApply = editingKey && !manual && stagedKeyMode !== undefined;
  $("value-prev").disabled = !canTurn;
  $("value-next").disabled = !canTurn;
  valuePush.setAttribute("aria-disabled", !canApply);
  valuePush.toggleAttribute("data-staged", canApply);
  if (!parameterPage) return;

  const modeName = value => keyModeNames[value] ?? "—";
  const rows = isTone ? [["DCO 2 Fine Tune", fineTune?.value ?? "—"]] : [
    ["A/B Balance", balance?.value ?? "—"],
    ["Key Mode", stagedKeyMode === undefined ? modeName(keyMode?.value) :
      `${modeName(keyMode?.value)} → ${modeName(stagedKeyMode)}`],
  ];
  $("parameter-title").textContent = isTone ?
    `TONE EDIT / ${target === "both" ? "A+B" : target === "1" ? "A" : "B"}` : "PATCH EDIT";
  $("parameter-source").textContent = !output ? "DEMO" : canApply ? "PENDING" :
    current?.origin.toUpperCase() ?? "UNKNOWN";
  $("parameter-list").replaceChildren(...rows.map(([label, value], index) => {
    const row = document.createElement("li");
    for (const text of [label, value]) {
      const cell = document.createElement("span");
      cell.textContent = text;
      row.append(cell);
    }
    if (index === parameterIndex) row.setAttribute("aria-current", "true");
    if (index === 1 && canApply) row.dataset.staged = "";
    return row;
  }));
  const hint = parameterError || (manual ? "Wait for the panel send to finish." :
    isTone && target === "both" ? "Select Tone A or B to adjust Fine Tune." :
    editingKey ? "Turn VALUE to preview. Push VALUE to apply." :
    !current ? "Recall on the rack with MIDI feedback to get the current value." :
    "Scroll VALUE or use its − / + buttons.");
  if ($("browse-help").textContent !== hint) $("browse-help").textContent = hint;
}

function sendPatchEdits(edits, label) {
  let sent = 0;
  try {
    for (const [address, value] of edits) {
      const bytes = encodePatchEdit(Number(channel.value), address, value);
      output.send(bytes);
      sent++;
      patchValues.set(address, { value, origin: "Sent" });
      log("TX", bytes, label);
    }
    return true;
  } catch (error) {
    if (sent) for (const [address] of edits) patchValues.delete(address);
    parameterError = sent ? "Key Mode partially sent. Press VALUE to retry or check the rack." :
      `Could not send ${label}: ${error.message}`;
    status(parameterError);
    return false;
  }
}

function turnValue(delta) {
  if (!parameterPage || manual) return;
  const { balance, keyMode, fineTune } = currentParameterValues();
  const retrying = Boolean(parameterError);
  parameterError = "";
  if (parameterPage === "tone") {
    if (target === "both" || !fineTune) return;
    const tone = Number(target);
    if (!output) demo.fineTune[tone] = clamp(fineTune.value + delta);
    else if (shared) nudgeSharedControl(fineTuneAddress, delta);
    else {
      const current = pending.get(fineTuneAddress)?.[0]?.value ?? fineTune.value;
      const value = clamp(current + delta);
      if (value !== current) {
        active = fineTuneAddress;
        panel.set(fineTuneAddress, value);
        showPosition(fineTuneAddress, value);
        pickup.add(fineTuneAddress);
        enqueue(fineTuneAddress, [{ tone, address: fineTuneAddress, value }]);
      }
    }
  } else if (parameterIndex === 0) {
    if (!balance) return;
    const value = clamp(balance.value + delta);
    if (!output) demo.balance = value;
    else if (value !== balance.value && sendPatchEdits([[patchBalanceAddress, value]], "Patch Balance") && retrying) {
      status("Patch Balance sent.");
    }
  } else {
    const mode = stagedKeyMode ?? keyMode?.value;
    const next = mode === undefined || mode >= keyModes.length ? (delta > 0 ? 0 : keyModes.length - 1) :
      Math.max(0, Math.min(keyModes.length - 1, mode + delta));
    stagedKeyMode = next === keyMode?.value ? undefined : next;
  }
  valueAngle += delta * 18;
  valuePush.style.setProperty("--encoder-angle", `${valueAngle}deg`);
  renderParameterEdit();
}

$("value-prev").addEventListener("click", () => turnValue(-1));
$("value-next").addEventListener("click", () => turnValue(1));
valuePush.addEventListener("wheel", event => {
  if (!parameterPage || !event.deltaY || event.ctrlKey) return;
  event.preventDefault();
  turnValue(Math.sign(event.deltaY));
}, { passive: false });
valuePush.addEventListener("click", () => {
  if (writeDemo.confirming) {
    writeDemo.confirm();
    $("browse-back").focus();
    return;
  }
  if (parameterPage !== "patch" || parameterIndex !== 1 || stagedKeyMode === undefined || manual) return;
  parameterError = "";
  if (!output) {
    demo.keyMode = stagedKeyMode;
    stagedKeyMode = undefined;
  } else {
    releaseTestNote();
    // Clear the extended mode before applying a base mode (Dual, Split, Whole A/B).
    if (sendPatchEdits([[keyModeExtensionAddress, 0], [keyModeAddress, stagedKeyMode]], "Key Mode")) {
      status(`Key Mode sent · ${keyModes[stagedKeyMode]}. Check the rack.`);
      stagedKeyMode = undefined;
    }
  }
  renderParameterEdit();
});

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
  if (browseMode === "patch") renderBrowse();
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

function sendRecall(bytes, label, slot, tone = null) {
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
    if (!tone && target !== "1") selectTarget("1");
    recalled.set(tone ?? "patch", { slot, confirmed: false });
    log("TX", bytes, label);
    status(`${label} sent · check the rack or MIDI input for confirmation.`);
  } catch (error) {
    status(`Could not send recall: ${error.message}`);
  }
  updateDisplay();
  renderBrowse();
}

function recallPatch(slot) {
  const program = slot + patchBankOffset();
  const name = patchNames[program];
  const label = name ? `${patchSlotLabel(slot)} · ${name}` : patchSlotLabel(slot);
  const bytes = shared ? shared.recall(program) :
    encodePatchRecall(Number(channel.value), patchMemory.value, slot);
  sendRecall(bytes, `Recall ${patchMemory.value} Patch ${label}`, program);
}

function recallTone(tone, number) {
  const bytes = shared ? shared.loadTone(tone, number) : encodeToneLoad(Number(channel.value), tone, number);
  sendRecall(bytes, `Load Tone ${tone === 1 ? "A" : "B"} · ${number}`, number, tone);
}

$("recall-patch").addEventListener("click", () => recallPatch(Number(patchSlot.value)));
patchMemory.addEventListener("change", () => {
  if (browseMode === "patch") browseSlot = browseStart();
  renderPatchNames();
});
clearPatchNames.addEventListener("click", () => {
  const offset = patchBankOffset();
  for (let slot = 0; slot < 64; slot++) delete patchNames[offset + slot];
  savePatchNames();
});
for (const [id, tone] of [["load-tone-a", 1], ["load-tone-b", 2]]) {
  $(id).addEventListener("click", () => recallTone(tone, Number(toneNumber.value)));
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
    renderBrowse();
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
      renderBrowse();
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

function nudgeSharedControl(address, delta) {
  active = address;
  if (shared.engine.nudge_control(address, delta)) {
    const position = shared.engine.panel_position(address);
    panel.set(address, position);
    showPosition(address, position);
    if (timer === undefined) sendNext();
  }
  updateDisplay();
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
  // A queued callback from an old input cannot update the new link.
  if (event.currentTarget && event.currentTarget !== input) return;
  const bytes = Array.from(event.data);
  if (bytes[0] !== 0xF0) return;
  const displayResult = remoteDisplay.receive(bytes, input);
  if (displayResult !== null) {
    if ($("log-display").checked) log("DISPLAY RX", bytes, displayResult);
    return;
  }
  const patchParameters = bytes[5] === 0x30 && (bytes[2] === 0x35 || bytes[2] === 0x36);
  const result = shared && !patchParameters ? shared.receive(bytes) : decodeFeedback(bytes, Number(channel.value));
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
    if (!result.tone && target !== "1") selectTarget("1");
    if (!result.tone || result.number < 100) {
      recalled.set(result.tone ?? "patch", { slot: result.number + (result.tone ? 1 : 0), confirmed: true });
    }
  }
  if (result.kind === "patch") {
    patchValues.clear();
    stagedKeyMode = undefined;
    names.patch = result.name;
    if (patchRecall?.until > performance.now() && patchRecall.number !== null) {
      rememberPatchName(patchRecall.number, result.name);
    }
    patchRecall = undefined;
  }
  for (const [address, value] of result.patchEdits ?? []) {
    if (address !== patchBalanceAddress && patchValues.get(address)?.value !== value) {
      stagedKeyMode = undefined;
    }
    patchValues.set(address, { value, origin: "Rack" });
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
  renderBrowse();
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
  remoteDisplay.setSource(input, Number(channel.value));
  if (input) input.onmidimessage = receive;
  selectPatchNames();
  status(output ? `Ready · ${output.name || "MIDI output"} · channel ${channel.value}` :
    "Select a MIDI output. The panel also works offline.");
  updateManual();
  updateTestNote();
  updateDisplay();
  renderBrowse();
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
  else {
    remoteDisplay.setSource(null, Number(channel.value));
    updateDisplay();
    renderBrowse();
  }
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
  $("target").querySelector(`input[value="${target}"]`).checked = true;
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
      nudgeSharedControl(address, delta);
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
remoteDisplay.setSource(null, Number(channel.value));
updateManual();
updateDisplay();
