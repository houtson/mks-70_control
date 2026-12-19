export function createWriteDemo({ refresh, patchSlotLabel, initialSlot, sourceName, patchName }) {
  const element = id => document.getElementById(id);
  const source = element("write-source");
  const memory = element("write-memory");
  const storedSlots = new Map();
  const labels = { patch: "Patch", 1: "Tone A", 2: "Tone B" };
  let stage;
  let slot;
  let name;

  const isPatch = () => source.value === "patch";
  const maxSlot = () => isPatch() ? 63 : 49;
  const slotKey = () => `${isPatch() ? "patch" : "tone"}:${memory.value}:${slot}`;
  const bank = () => memory.selectedOptions[0].text;
  const slotLabel = () => isPatch() ? patchSlotLabel(slot) : String(slot + 1).padStart(2, "0");
  const resetSlot = () => {
    slot = initialSlot(source.value, memory.value);
    refresh();
  };
  source.addEventListener("change", resetSlot);
  memory.addEventListener("change", resetSlot);

  return {
    get active() { return Boolean(stage); },
    get choosing() { return stage === "choose"; },
    get confirming() { return stage === "review"; },
    get patch() { return isPatch(); },
    open(kind, bankName) {
      stage = "choose";
      source.value = kind;
      memory.value = bankName;
      resetSlot();
    },
    close() {
      stage = undefined;
    },
    back() {
      stage = stage === "review" ? "choose" : undefined;
      refresh();
    },
    canTurn(delta) {
      return stage === "choose" && (delta < 0 ? slot > 0 : slot < maxSlot());
    },
    turn(delta) {
      if (stage !== "choose") return 0;
      const next = Math.max(0, Math.min(maxSlot(), slot + delta));
      const moved = next - slot;
      slot = next;
      return moved;
    },
    review() {
      if (stage !== "choose") return;
      name = sourceName(source.value) || `Edited ${labels[source.value]}`;
      stage = "review";
      refresh();
    },
    confirm() {
      if (stage !== "review") return;
      storedSlots.set(slotKey(), name);
      stage = "complete";
      refresh();
    },
    render() {
      element("write-display").hidden = !stage;
      element("write-settings").hidden = stage !== "choose";
      element("write").setAttribute("aria-expanded", Boolean(stage));
      if (!stage) return;
      const previous = storedSlots.get(slotKey());
      const rackName = isPatch() ? patchName(memory.value, slot) : "";
      const selectedSource = labels[source.value];
      const destination = `${bank()} ${isPatch() ? slotLabel() : `Tone ${slotLabel()}`}`;
      element("write-title").textContent = stage === "complete" ? "PRACTICE WRITE COMPLETE" :
        stage === "review" ? `OVERWRITE ${destination.toUpperCase()}?` :
        `WRITE ${selectedSource.toUpperCase()}`;
      element("write-destination").textContent = stage === "review" ? `From ${selectedSource} · ${name}` : destination;
      element("write-slot-name").textContent = stage === "complete" ? name :
        previous ? `Practice slot: ${previous}` : rackName ? `Rack name: ${rackName}` : "Existing sound unknown";
      element("browse-help").textContent = stage === "complete" ? "Practice slot updated. Press BACK." :
        stage === "review" ? "Push VALUE to confirm the practice overwrite, or BACK to change the destination." :
        "Turn BROWSE to choose a slot. Push BROWSE to review.";
    },
  };
}
