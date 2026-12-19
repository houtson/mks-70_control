#!/usr/bin/env python3
"""Offline decoder and optional live MIDI monitor for experimental display echo."""
from __future__ import annotations

import argparse
from dataclasses import dataclass

from display_echo import FRAME_LENGTH, MESSAGE_HEADER


@dataclass(frozen=True)
class Snapshot:
    channel: int
    characters: bytes
    attributes: tuple[int, ...]

    @property
    def text(self) -> str:
        # Keep the raw bytes available; unknown MKS-specific glyphs are placeholders.
        return "".join(chr(c) if 32 <= c <= 126 else "·" for c in self.characters)


def decode(frame: bytes) -> Snapshot | None:
    if (len(frame) != FRAME_LENGTH or frame[:6] != MESSAGE_HEADER or
            frame[6] >= 16 or frame[7] != 1 or frame[-1] != 0xf7 or
            any(v >= 128 for v in frame[1:-1]) or
            any(v > 63 for v in frame[40:50]) or frame[50] > 15):
        return None
    attrs = tuple((frame[40 + i // 3] >> (2 * (i % 3))) & 3 for i in range(32))
    return Snapshot(frame[6] + 1, frame[8:40], attrs)


def show(snap: Snapshot) -> None:
    print(f"CH {snap.channel:02d}  |{snap.text}|  ATTR " +
          "".join(str(v) for v in snap.attributes), flush=True)


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__)
    group = p.add_mutually_exclusive_group(required=True)
    group.add_argument("--list", action="store_true", help="list available MIDI input ports")
    group.add_argument("--port", help="receive-only listen on an exact MIDI input port name")
    group.add_argument("--hex", help="decode a single complete frame supplied as hex")
    args = p.parse_args()
    if args.hex is not None:
        snap = decode(bytes.fromhex(args.hex))
        if snap is None:
            p.error("not a recognised display snapshot")
        show(snap)
        return
    try:
        import mido
    except ImportError:
        p.error("live monitoring needs mido and python-rtmidi (not required for offline decoding)")
    if args.list:
        print("\n".join(mido.get_input_names()))
        return
    # Use no output port, never transmit or change synth state.
    with mido.open_input(args.port) as port:
        print(f"Listening on {port.name}; Ctrl-C to stop")
        try:
            for message in port:
                if message.type == "sysex":
                    snap = decode(bytes([0xf0, *message.data, 0xf7]))
                    if snap is not None:
                        show(snap)
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
