"""Emulator-only control for the $D31A race. Never emits an update package."""
from hashlib import sha256


def scan_control(r6):
    rom = bytearray(r6)
    original = bytes.fromhex("df837f00c9de8308df83a600270c847f97cadec5ad00de836f007c00c996c9818026e239")
    if rom[0x5302:0x5326] != original:
        raise ValueError("unexpected pending note scanner")
    # D2F2/D2FB enter with IRQ enabled, X one below the selected table.
    # Test empty slots with IRQ enabled. Claim only non-empty entries.
    # This changes register and scratch lifetimes, interrupt latency, loop
    # timing and stack depth. It is deliberately outside the firmware builder.
    rom[0x5302:0x5326] = bytes.fromhex(
        "5f 08 a6 00 27 14 "        # CLRB / INX / LDAA ,X / BEQ next
        "0f a6 00 6f 00 0e "        # SEI / reread / clear / CLI
        "3c 37 84 7f d7 c9 97 ca "  # PSHX PSHB / mask / save index and value
        "de c5 ad 00 33 38 "        # native callback / PULB PULX
        "5c 2a e4 d7 c9 17 df 83 39 01"  # INCB / BPL loop / terminal state
    )
    rom[0x7fea:0x7fec] = bytes.fromhex("156a")
    if sha256(rom).hexdigest() != "7dbd9969b37b8be49cb5b6d1444cf8712d394638bbbad8ecc9508d7fa2035875":
        raise ValueError("unexpected scan control image")
    return bytes(rom)
