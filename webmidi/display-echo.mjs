// Private display snapshot protocol from firmware_patch/display_echo.py.
// A separate, passive receiver: no MIDI output or control-engine dependency.
const signature = [0xf0, 0x7d, 0x4d, 0x4b, 0x53];
export const displayWidth = 32;

export function isDisplayMessage(bytes) {
  return bytes.length >= signature.length &&
    signature.every((byte, index) => bytes[index] === byte);
}

export function displayGlyph(byte) {
  // Captured firmware screens encode numeric values as native 0..9 glyphs.
  // Other non-printing glyphs have not been mapped against the physical VFD.
  if (byte >= 0 && byte <= 9) return String(byte);
  return byte >= 32 && byte <= 126 ? String.fromCharCode(byte) : "·";
}

export function decodeDisplay(bytes) {
  if (!isDisplayMessage(bytes) || bytes.length !== 52 ||
      bytes[5] !== 1 || bytes[6] >= 16 || bytes[7] !== 1 ||
      bytes[51] !== 0xf7 ||
      Array.from(bytes).slice(1, -1).some(byte => !Number.isInteger(byte) || byte < 0 || byte > 127)) return null;
  const packed = Array.from(bytes).slice(40, 51);
  if (packed.slice(0, 10).some(byte => byte > 63) || packed[10] > 15) return null;
  const characters = Array.from(bytes).slice(8, 40);
  const attributes = characters.map((_, index) =>
    (packed[Math.floor(index / 3)] >> (2 * (index % 3))) & 3);
  return { channel: bytes[6] + 1, characters, attributes,
    text: characters.map(displayGlyph).join("") };
}

function sameSnapshot(a, b) {
  return a && a.channel === b.channel &&
    a.characters.every((byte, i) => byte === b.characters[i] && a.attributes[i] === b.attributes[i]);
}

// Source identity is the selected MIDIInput object, not the MIDI output,
// editing target or an unrelated controller port. Silence never expires it.
export function createDisplayReceiver(onChange, now = () => new Date()) {
  let input = null;
  let channel = 0;
  let snapshot = null;
  let updatedAt = null;
  function publish() {
    onChange({ channel, snapshot, updatedAt,
      status: !input ? "Disconnected" : snapshot ? "Received" : "Waiting for display" });
  }
  return {
    setSource(nextInput, nextChannel) {
      nextInput = nextInput ?? null;
      if (input === nextInput && channel === nextChannel) return;
      input = nextInput;
      channel = nextChannel;
      snapshot = null;
      updatedAt = null;
      publish();
    },
    receive(bytes, source) {
      if (!isDisplayMessage(bytes)) return null; // leave native messages to caller
      const next = decodeDisplay(bytes);
      if (!next) return "invalid display snapshot";
      if (!input || source !== input) return "display from unselected input";
      if (next.channel !== channel) return "display on other channel";
      if (sameSnapshot(snapshot, next)) return "duplicate display snapshot";
      snapshot = next;
      updatedAt = now();
      publish();
      return "display snapshot";
    },
  };
}

export function attachRemoteDisplay({ screen, status, channelLabel, updated }) {
  const cells = Array.from({ length: displayWidth }, () => {
    const cell = screen.ownerDocument.createElement("span");
    cell.className = "remote-display-cell";
    cell.setAttribute("aria-hidden", "true");
    cell.textContent = " ";
    return cell;
  });
  screen.replaceChildren(...cells);
  return createDisplayReceiver(({ channel, snapshot, updatedAt, status: state }) => {
    for (let i = 0; i < displayWidth; i++) {
      const cell = cells[i];
      cell.textContent = snapshot ? displayGlyph(snapshot.characters[i]) : " ";
      if (snapshot) {
        // Preserve the original bits independently of glyph rendering.
        cell.dataset.glyph = snapshot.characters[i].toString(16).padStart(2, "0");
        cell.dataset.attribute = String(snapshot.attributes[i]);
      } else {
        delete cell.dataset.glyph;
        delete cell.dataset.attribute;
      }
    }
    screen.setAttribute("aria-label", snapshot ? `Rack display: ${snapshot.text}` : "No rack display received");
    status.textContent = state;
    status.dataset.state = snapshot ? "received" : state === "Disconnected" ? "disconnected" : "waiting";
    channelLabel.textContent = channel >= 1 && channel <= 16 ? `Control channel ${channel}` : "Control channel —";
    updated.textContent = updatedAt ? `Last update ${updatedAt.toLocaleTimeString([], { hour12: false })}` : "No update yet";
  });
}
