const defaults = [0x22, 0x23, 0x25, 0x24, 0x26, 0x2E, 0x1C, 0x1D,
  0x2F, 0x30, 0x31, 0x32, 0x34, 0x35, 0x36, 0x37];
const previousTopOrder = [0x1C, 0x1D, 0x25, 0x24, 0x2E, 0x26];
const pads = ["Edit target · A / B / Both", "Shared DCO dynamics", "Shared DCO envelope",
  "MANUAL", "HPF", "Filter envelope", "Chorus", "LFO waveform"];

export function attachControllerInput({ groups, move, nudge, assign, tap, report, ready }) {
  const portSelect = document.getElementById("controller-in");
  const channel = document.getElementById("controller-channel");
  const behaviour = document.getElementById("controller-behaviour");
  const status = document.getElementById("controller-status");
  const activity = document.getElementById("controller-activity");
  const rearm = document.getElementById("controller-rearm");
  const table = document.getElementById("controller-map");
  const seen = new Set();
  const pressed = new Set();
  let midi;
  let port;
  let bindings = new Map();
  let padBindings = new Map();
  const profiles = new Map();

  for (let number = 1; number <= 16; number++) channel.add(new Option(number, number));
  channel.value = 16;

  const rows = defaults.map((address, index) => {
    const row = table.insertRow();
    const label = row.insertCell();
    const slot = `${index < 8 ? "Top" : "Bottom"} ${index % 8 + 1}`;
    label.textContent = slot;
    const cc = document.createElement("input");
    cc.type = "number";
    cc.min = 0;
    cc.max = 127;
    cc.value = 16 + index;
    cc.setAttribute("aria-label", `${slot} CC number`);
    row.insertCell().append(cc);
    const parameter = document.createElement("select");
    parameter.setAttribute("aria-label", `${slot} parameter`);
    parameter.add(new Option("Unassigned", ""));
    for (const [group, controls] of groups) {
      for (const control of controls) {
        if (!control.options) parameter.add(new Option(`${group} · ${control.label}`, control.address));
      }
    }
    parameter.value = address;
    row.insertCell().append(parameter);
    cc.addEventListener("change", save);
    parameter.addEventListener("change", save);
    return { cc, parameter };
  });
  const padNotes = pads.map((label, index) => {
    const row = document.getElementById("controller-pads").insertRow();
    row.insertCell().textContent = index + 1;
    const note = document.createElement("input");
    note.type = "number";
    note.min = 0;
    note.max = 127;
    note.value = 36 + index;
    note.setAttribute("aria-label", `Pad ${index + 1} MIDI note`);
    note.addEventListener("change", save);
    row.insertCell().append(note);
    row.insertCell().textContent = label;
    return note;
  });

  function resetTracking() {
    seen.clear();
    pressed.clear();
  }

  function configure() {
    channel.disabled = behaviour.disabled = rearm.disabled = !port;
    for (const { cc, parameter } of rows) cc.disabled = parameter.disabled = !port;
    for (const note of padNotes) note.disabled = !port;
    resetTracking();
    activity.hidden = !port;
    activity.textContent = "Waiting for a CC or note on this port.";
    bindings = new Map();
    const assigned = new Set();
    let invalid = false;
    for (const { cc, parameter } of rows) {
      if (!parameter.value) continue;
      const number = cc.valueAsNumber;
      const address = Number(parameter.value);
      if (!Number.isInteger(number) || number < 0 || number > 127 || bindings.has(number) || assigned.has(address)) {
        invalid = true;
        break;
      }
      bindings.set(number, address);
      assigned.add(address);
    }
    if (invalid || !port) bindings.clear();
    padBindings = new Map();
    let invalidPads = false;
    for (const [pad, note] of padNotes.entries()) {
      if (note.value === "") continue;
      const number = note.valueAsNumber;
      if (!Number.isInteger(number) || number < 0 || number > 127 || padBindings.has(number)) {
        invalidPads = true;
        break;
      }
      padBindings.set(number, pad + 1);
    }
    if (invalidPads || !port) padBindings.clear();
    assign(new Set(bindings.values()), behaviour.value === "relative");
    if (invalid) status.textContent = "Use a unique CC number and parameter on each assigned row.";
    else if (invalidPads) status.textContent = "Use a unique MIDI note number for each pad.";
    else if (port) status.textContent = `${bindings.size} mapped knobs · ${padBindings.size} mapped pads · channel ${channel.value}`;
    else status.textContent = "Select the Launch Control input to enable the mapping.";
  }

  function save() {
    configure();
    if (!port) return;
    const profile = {
      version: 4,
      channel: channel.value,
      behaviour: behaviour.value,
      entries: rows.map(({ cc, parameter }) => [cc.value, parameter.value]),
      padNotes: padNotes.map(note => note.value),
    };
    profiles.set(port.id, profile);
    try {
      localStorage.setItem(`mks70:controller:${port.id}`, JSON.stringify(profile));
    } catch {
      // Keep the profile in memory if browser storage is unavailable.
    }
  }

  function restore() {
    let profile = profiles.get(port.id);
    try {
      profile ??= JSON.parse(localStorage.getItem(`mks70:controller:${port.id}`));
    } catch {
      // A missing profile uses the default Launch Control template.
    }
    channel.value = Number(profile?.channel) >= 1 && Number(profile.channel) <= 16 ? profile.channel : 16;
    const launchControl3 = /\b(?:LC3|Launch Control 3)\b/i.test(port.name ?? "");
    const savedBehaviour = profile?.behaviour;
    behaviour.value = savedBehaviour === "relative" || savedBehaviour === "absolute" ?
      savedBehaviour : (launchControl3 ? "relative" : "absolute");
    const usesPreviousTopOrder = (profile?.version ?? 1) < 3 && previousTopOrder.every((address, offset) => {
      const entry = profile?.entries?.[offset + 2];
      const previousKeyFollow = !profile?.version && offset === 5 && Number(entry?.[1]) === 0x29;
      return Number(entry?.[0]) === 18 + offset && (Number(entry?.[1]) === address || previousKeyFollow);
    });
    const usesPreviousFilterOrder = profile?.version === 3 && [0x2E, 0x26].every((address, offset) => {
      const entry = profile.entries?.[offset + 4];
      return Number(entry?.[0]) === 20 + offset && Number(entry?.[1]) === address;
    });
    rows.forEach(({ cc, parameter }, index) => {
      const entry = profile?.entries?.[index];
      cc.value = Array.isArray(entry) ? entry[0] : 16 + index;
      const oldDefault = !profile?.version && index === 7 && Number(entry?.[0]) === 23 && Number(entry?.[1]) === 0x29;
      const reordered = (usesPreviousTopOrder && index >= 2 && index < 8) ||
        (usesPreviousFilterOrder && (index === 4 || index === 5));
      parameter.value = Array.isArray(entry) && !oldDefault && !reordered ? entry[1] : defaults[index];
    });
    padNotes.forEach((note, index) => { note.value = profile?.padNotes?.[index] ?? 36 + index; });
  }

  function receive(event) {
    if (event.data?.length !== 3) return;
    const [type, number, value] = event.data;
    const command = type & 0xF0;
    const isNote = command === 0x80 || command === 0x90;
    if ((!isNote && command !== 0xB0) || number > 127 || value > 127) return;
    const receivedChannel = (type & 0x0F) + 1;
    const message = `${isNote ? "Note" : "CC"} ${number} · value ${value} · ch ${receivedChannel}`;
    const mapping = isNote ? padBindings : bindings;
    const matchesChannel = receivedChannel === Number(channel.value);
    const mapped = mapping.has(number);
    const result = matchesChannel ? (mapped ? "mapped" : "unassigned") : `listening on ch ${channel.value}`;
    activity.textContent = `${message} · ${result}`;
    report([type, number, value], activity.textContent);
    if (!matchesChannel || !mapped) return;
    if (isNote) {
      if (command === 0x90 && value > 0) pressed.add(number);
      else if (pressed.delete(number)) tap(padBindings.get(number));
      return;
    }
    if (behaviour.value === "relative") {
      if (value !== 64) nudge(bindings.get(number), value - 64);
      return;
    }
    if (move(bindings.get(number), value, !seen.has(number))) seen.add(number);
    else seen.delete(number);
  }

  function select() {
    if (port) port.removeEventListener("midimessage", receive);
    port = midi.inputs.get(portSelect.value);
    if (port) {
      restore();
      port.addEventListener("midimessage", receive);
      const selected = port;
      selected.open().then(() => {
        if (port === selected) ready(selected.name || selected.id);
      }, error => {
        if (port !== selected) return;
        selected.removeEventListener("midimessage", receive);
        port = undefined;
        portSelect.value = "";
        configure();
        status.textContent = `Could not open the controller input. ${error.message}`;
      });
    }
    configure();
  }

  portSelect.addEventListener("change", select);
  channel.addEventListener("change", save);
  behaviour.addEventListener("change", save);
  rearm.addEventListener("click", configure);
  configure();

  return {
    resetTracking,
    refresh(access) {
      midi = access;
      const previous = portSelect.value;
      portSelect.replaceChildren(new Option("None", ""));
      for (const item of midi.inputs.values()) {
        if (item.state === "connected") portSelect.add(new Option(item.name || item.id, item.id));
      }
      if ([...portSelect.options].some(option => option.value === previous)) portSelect.value = previous;
      if (midi.inputs.get(portSelect.value) !== port) select();
    },
  };
}
