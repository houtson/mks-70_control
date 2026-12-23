"""Exercise one update of the MKS-70 v1.06 ADSRs with local module ROMs.

Supply one or both module images on the command line. This is a deliberately
small 8031 instruction interpreter for those routines, with no device I/O.
"""
import argparse
from hashlib import sha256
from pathlib import Path

IMAGES = {
    "0b722a985655d222d3b10538b58f3f6580d8e2351dcd703ff1c104d45ab3059e": "B",
    "7d573f79fdb4debf719ab70e48dbef9403ced96ce32e687e13a5644ce90f88ba": "C",
}
ATTACK, DECAY, RELEASE = range(3)


def step(rom, env, stage, level, rate, sustain):
    """Run one call from the jump table to RET. Use voice one and no key follow."""
    pc = (0x100E, 0x1010)[env]
    ram = bytearray(256)
    high = (0x60, 0x6C)[env]
    ram[0:2] = high, high + 1  # R0 and R1 point at the envelope accumulator.
    ram[high:high+2] = level.to_bytes(2, 'big')
    base = 0x3E + 4 * env
    ram[base:base+4] = rate * 2, rate * 2, sustain * 2, rate * 2
    bits = [False, stage == DECAY, stage != RELEASE]  # trigger, peaked, gate
    a = carry = dptr = 0

    def fetch():
        nonlocal pc
        byte = rom[pc]
        pc += 1
        return byte

    def operand(op):
        mode = op & 15
        if mode == 4:
            return fetch()
        if mode == 5:
            return ram[fetch()]
        if mode <= 7:
            return ram[ram[mode - 6]]
        return ram[mode - 8]

    for _ in range(100):
        op = fetch()
        if op == 0x22:  # RET
            return ram[high] * 256 + ram[high+1]
        if op == 0:
            continue
        if op in (0x01, 0x21):  # AJMP within this 2 KiB page
            pc = (pc & 0xF800) | ((op & 0xE0) << 3) | fetch()
        elif op in (0x20, 0x30, 0x40, 0x50, 0x60, 0x70):
            if op < 0x40:
                take = bits[fetch()] == (op == 0x20)
            else:
                take = {0x40: carry, 0x50: not carry, 0x60: not a, 0x70: a}[op]
            rel = fetch()
            if take:
                pc += rel if rel < 128 else rel - 256
        elif op == 0xC3:
            carry = 0
        elif op in (0xC2, 0xD2):
            bits[fetch()] = op == 0xD2
        elif op == 0x74:
            a = fetch()
        elif op in (0x76, 0x77):
            ram[ram[op-0x76]] = fetch()
        elif 0xE5 <= op <= 0xEF:
            a = operand(op)
        elif op == 0xE4:
            a = 0
        elif op == 0xF5:
            ram[fetch()] = a
        elif op in (0xF6, 0xF7):
            ram[ram[op-0xF6]] = a
        elif 0xF8 <= op <= 0xFF:
            ram[op-0xF8] = a
        elif 0x88 <= op <= 0x8F:
            ram[fetch()] = ram[op-0x88]
        elif 0xA8 <= op <= 0xAF:
            ram[op-0xA8] = ram[fetch()]
        elif op == 0xA6:
            ram[ram[0]] = ram[fetch()]
        elif op == 0x54:
            a &= fetch()
        elif op == 0x90:
            dptr = fetch() * 256 + fetch()
        elif op == 0x93:
            a = rom[dptr + a]
        elif op == 0x04:
            a = (a + 1) & 255
        elif op == 0xA4:  # MUL AB
            ram[0xF0], a = divmod(a * ram[0xF0], 256)
            carry = 0
        elif 0x24 <= op <= 0x2F or 0x34 <= op <= 0x3F:
            carry, a = divmod(a + operand(op) + (carry if op >= 0x34 else 0), 256)
        elif 0x94 <= op <= 0x9F:
            a -= operand(op) + carry
            carry = int(a < 0)
            a &= 255
        else:
            raise ValueError(f"Unexpected instruction {op:02x} at {pc-1:04x}")
    raise ValueError("Envelope routine did not return")


def model(rom, stage, level, rate, sustain):
    hi = level >> 8
    offset = 0x1AB4 + 2 * rate
    coefficient = int.from_bytes(rom[offset:offset+2], 'big')
    if stage == ATTACK:
        if rate == 0:
            return 65535
        return min(65535, level + min(255, 319-hi) * coefficient // 256)
    target = 2 * sustain if stage == DECAY else 0
    return max(target * 256, level - max(1, hi-target) * coefficient // 256)


def check(path):
    rom = path.read_bytes()
    board = IMAGES.get(sha256(rom).hexdigest())
    if not board:
        raise ValueError(f"Unrecognised module image {path}")
    cases = 0
    for env in (0, 1):
        for stage in (ATTACK, DECAY, RELEASE):
            for rate in (0, 1, 32, 64, 96, 127):
                for sustain in (0, 32, 80, 127):
                    for hi in range(2 * sustain if stage == DECAY else 0, 256):
                        for lo in (0, 255):
                            level = hi * 256 + lo
                            args = stage, level, rate, sustain
                            actual = step(rom, env, *args)
                            expected = model(rom, *args)
                            if actual != expected:
                                raise ValueError((env, args, actual, expected))
                            cases += 1
    print(f"Module ROM {board} passed {cases} comparisons")
    print("level_high,attack_delta,decay_to_zero_delta,release_delta")
    for hi in (32, 64, 128, 192, 224):
        level = hi * 256
        print(hi, *(step(rom, 0, stage, level, 64, 0) - level for stage in range(3)), sep=",")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("images", nargs="+", type=Path)
    for image in parser.parse_args().images:
        check(image)
