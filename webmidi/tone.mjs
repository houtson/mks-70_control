import { groups } from "./tone-groups.mjs";
export { groups };

export const parameters = new Map(groups.flatMap(([, controls]) =>
  controls.map(control => [control.address, control])));

export const hex = value => value.toString(16).toUpperCase().padStart(2, "0");
export const patchBalanceAddress = 0x12;
export const keyModeAddress = 0x18;
export const keyModeExtensionAddress = 0x33;
const patchEditAddresses = [patchBalanceAddress, keyModeAddress, keyModeExtensionAddress];

export function encodeEdit(channel, tone, address, value) {
  if (!Number.isInteger(channel) || channel < 1 || channel > 16 ||
      ![1, 2].includes(tone) || !parameters.has(address) ||
      !Number.isInteger(value) || value < 0 || value > 127) {
    throw new RangeError("Invalid Vecoven 3.x Tone edit");
  }
  return [0xF0, 0x41, 0x36, channel - 1, 0x24, 0x20, tone, address, value, 0xF7];
}

export function encodePatchRecall(channel, memory, slot) {
  if (!Number.isInteger(channel) || channel < 1 || channel > 16 ||
      !["internal", "cartridge"].includes(memory) ||
      !Number.isInteger(slot) || slot < 0 || slot > 63) {
    throw new RangeError("Invalid Patch recall");
  }
  return [0xC0 | (channel - 1), slot + (memory === "cartridge" ? 64 : 0)];
}

export function encodeToneLoad(channel, tone, number) {
  if (!Number.isInteger(channel) || channel < 1 || channel > 16 ||
      ![1, 2].includes(tone) || !Number.isInteger(number) || number < 1 || number > 100) {
    throw new RangeError("Invalid Tone load");
  }
  const address = tone === 1 ? 0x1D : 0x26;
  return [0xF0, 0x41, 0x36, channel - 1, 0x24, 0x30, 0x01, address, number - 1, 0xF7];
}

export function encodePatchEdit(channel, address, value) {
  if (!Number.isInteger(channel) || channel < 1 || channel > 16 ||
      !patchEditAddresses.includes(address) || !Number.isInteger(value) || value < 0 || value > 127) {
    throw new RangeError("Invalid Vecoven 3.x Patch edit");
  }
  return [0xF0, 0x41, 0x36, channel - 1, 0x24, 0x30, 0x01, address, value, 0xF7];
}

export function decodeFeedback(bytes, channel) {
  if (bytes.length < 8 || bytes[0] !== 0xF0 || bytes.at(-1) !== 0xF7 ||
      bytes[1] !== 0x41 || bytes[3] !== channel - 1 || bytes[4] !== 0x24 ||
      bytes.slice(1, -1).some(value => value > 127)) return null;

  const operation = bytes[2];
  const tone = bytes[5] === 0x20 && [1, 2].includes(bytes[6]) ? bytes[6] : null;
  const patch = bytes[5] === 0x30 && bytes[6] === 1;
  const payload = [...bytes.slice(7, -1)];
  if (operation === 0x37 && bytes[5] === 0x30 && [1, 2].includes(bytes[6]) &&
      payload.length === 98 && payload[0] === 0 && payload[1] < 64 &&
      payload.slice(2).every(nibble => nibble < 16)) {
    const characters = Array.from({ length: 18 }, (_, index) => {
      // Each pair is high nibble first. The top bit carries other Patch data.
      const character = ((payload[2 + index * 2] << 4) | payload[3 + index * 2]) & 0x7F;
      return character < 10 ? character + 0x30 : character;
    });
    return { kind: "stored patch", number: payload[1] + (bytes[6] - 1) * 64, name: cleanName(characters) };
  }
  if (operation === 0x34 && (tone || patch) && payload.length === 2 && payload[1] === 0) {
    return { kind: "recall", tone, number: payload[0] };
  }
  if (operation === 0x34 && patch && payload.length === 3 && payload[0] === 0 && payload[2] === 0) {
    return { kind: "recall", tone: null, number: payload[1] };
  }
  if (operation === 0x35 && patch && payload.length >= 51) {
    const patchEdits = patchEditAddresses.filter(address => address < payload.length)
      .map(address => [address, payload[address]]);
    return { kind: "patch", name: cleanName(payload.slice(0, 18)), patchEdits };
  }
  if (operation === 0x36 && patch && payload.length > 0 && payload.length % 2 === 0) {
    const patchEdits = [];
    for (let index = 0; index < payload.length; index += 2) {
      if (patchEditAddresses.includes(payload[index])) patchEdits.push(payload.slice(index, index + 2));
    }
    if (patchEdits.length) return { kind: "patch edit", patchEdits };
  }
  if (operation === 0x35 && tone && payload.length === 59) {
    return {
      kind: "snapshot", tone, name: cleanName(payload.slice(0, 10)),
      edits: [...parameters.keys()].map(address => [address, payload[address]]),
    };
  }
  if (operation === 0x36 && tone && payload.length > 0 && payload.length % 2 === 0) {
    const edits = [];
    for (let index = 0; index < payload.length; index += 2) {
      if (parameters.has(payload[index])) edits.push(payload.slice(index, index + 2));
    }
    return { kind: "edit", tone, edits };
  }
  return null;
}

function cleanName(characters) {
  return String.fromCharCode(...characters).replace(/[\x00-\x1F\x7F]/g, " ").trim();
}
