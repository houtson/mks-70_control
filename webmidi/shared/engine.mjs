export async function loadEngine() {
  const response = await fetch(new URL("engine.wasm", import.meta.url), { cache: "no-cache" });
  if (!response.ok) throw new Error(`WebAssembly returned HTTP ${response.status}`);
  const { instance } = await WebAssembly.instantiate(await response.arrayBuffer());
  const engine = instance.exports;
  const bytes = (address, length) => new Uint8Array(engine.memory.buffer, address, length);
  const text = new TextDecoder();
  const feedbackKinds = [null, "recall", "patch", "snapshot", "edit", "stored patch"];

  return {
    engine,
    receive(data) {
      if (data.length > 128) return null;
      bytes(engine.midi_input(), data.length).set(data);
      const kind = feedbackKinds[engine.receive_midi(data.length)];
      if (!kind) return null;
      const name = bytes(engine.feedback_name(), 19);
      return {
        kind, tone: engine.feedback_tone() || null, number: engine.feedback_number(),
        name: text.decode(name.subarray(0, name.indexOf(0))),
      };
    },
    recall(program) {
      const length = engine.prepare_patch(program);
      return Array.from(bytes(engine.command_bytes(), length));
    },
    loadTone(tone, number) {
      const length = engine.prepare_tone(tone, number);
      return Array.from(bytes(engine.command_bytes(), length));
    },
    prepare(now) {
      const count = engine.prepare_edits(now);
      if (!count) return [];
      const packet = bytes(engine.edit_bytes(), count * 10);
      return Array.from({ length: count }, (_, index) => Array.from(packet.subarray(index * 10, index * 10 + 10)));
    },
    tone(address, tone) {
      const source = engine.tone_source(address, tone - 1);
      if (source) return { value: engine.tone_value(address, tone - 1), origin: source === 1 ? "Sent" : "Rack" };
    },
  };
}
