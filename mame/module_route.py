"""Logical SCI destinations from the two supplied Roland 1.03 module ROMs.

This models the receive decision only, without queue timing or a physical UART.
Selectors are internal bytes, never part of an external SysEx frame.
"""
from hashlib import sha256
from pathlib import Path

MIDI = 0xf5
BOARDS = (0xf1, 0xf9, 0xf4)
MODULES = {
    "b-v103.ic1": "0b722a985655d222d3b10538b58f3f6580d8e2351dcd703ff1c104d45ab3059e",
    "c-v103.ic1": "7d573f79fdb4debf719ab70e48dbef9403ced96ce32e687e13a5644ce90f88ba",
}


def verify_modules():
    for name, expected in MODULES.items():
        rom = (Path(__file__).parent / "mks70" / name).read_bytes()
        if sha256(rom).hexdigest() != expected:
            raise ValueError(f"Unexpected reference module {name}")
        # 8031 receive ISR. CJNE A,#selector,+6 then SETB/CLR local
        # bit 0F and CLR external bit 14, or the inverse for MIDI.
        for i, selector in enumerate((0xf4, 0xf1, 0xf9, MIDI)):
            p = 0x200c + i * 9
            local = selector == 0xf4 or selector == (0xf1 if name[0] == "b" else 0xf9)
            action = bytes((0xd2 if local else 0xc2, 15, 0xc2, 20))
            if selector == MIDI:
                action = bytes((0xd2, 20, 0xc2, 15))
            if rom[p:p+9] != bytes((0xb4, selector, 6)) + action + b"\x21\x9f":
                raise ValueError(f"Unexpected selector at {name} {p:04x}")
        if rom[0x2041:0x2047] != bytes.fromhex("20 14 03 b4 f8 17"):
            raise ValueError("Unexpected MIDI/clock gate")


def destinations(stream):
    """Yield (time, byte, destination) after consuming internal selectors."""
    selected = None
    for when, value in stream:
        if value in BOARDS or value == MIDI:
            selected = value
        elif value != 0xfd:  # separate native command at $2030
            yield when, value, MIDI if value == 0xf8 else selected


def external(stream):
    return [(t, b) for t, b, dest in destinations(stream) if dest == MIDI]


def check_routed(stream, priority=False):
    """Check both routing and explicit selection, even when already on MIDI."""
    from functional_test import sysex_frames, require, DISPLAY_PREFIX
    frames = sysex_frames(separate_priority(stream)[0] if priority else stream)
    require(sysex_frames(external(stream)) == frames, "SysEx outside MIDI Out route")
    previous = {t: stream[i-1][1] if i else None for i, (t, _) in enumerate(stream)}
    for frame in frames:
        if frame.data.startswith(DISPLAY_PREFIX):
            require(previous[frame.start] == MIDI, "private frame without F5")
    # No voice traffic may leak to DIN after a private message. These
    # regression fixtures expect only SysEx and clock on the external route.
    inside = False
    for _, value in external(stream):
        if value == 0xf0:
            inside = True
        if not inside and value != 0xf8:
            raise AssertionError(f"Unexpected DIN byte {value:02x} outside SysEx")
        if value == 0xf7:
            inside = False


def separate_priority(stream):
    """Separate r8 board interruptions from private frames, keeping timestamps.

    Return the serial stream with mid-frame board sequences removed and the
    timestamps of the removed selectors/commands. Retain real-time clock.
    Reject a pause in a native frame, an unclosed pause or a missing F5.
    """
    from functional_test import require, DISPLAY_PREFIX
    serial, interrupts = [], set()
    pending = None
    paused = interrupted = False
    for t, b in stream:
        if pending is None:
            if b == 0xf0:
                pending = bytearray()
            serial.append((t, b))
            continue
        if b == 0xf8:
            serial.append((t, b))
            continue
        if b in BOARDS:
            paused = interrupted = True
        if b == MIDI:
            interrupted = True
            paused = False
            interrupts.add(t)
            continue
        if paused:
            require(b not in (0xf0, 0xf7), "SysEx boundary on board route")
            interrupts.add(t)
            continue
        serial.append((t, b))
        pending.append(b)
        if b == 0xf7:
            if interrupted:
                require((b"\xf0" + pending).startswith(DISPLAY_PREFIX), "native frame interrupted")
            pending = None
            interrupted = False
    require(pending is None and not paused, "missing MIDI resume or F7")
    return serial, interrupts
