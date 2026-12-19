#!/usr/bin/env python3
"""Exercise the actual MAME PortMidi byte-assembler with a stub Pm_Write.

Pass the MAME 0.289 source directory (after applying our patches).
No macOS MIDI server, real endpoint, firmware or external library required.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path, help="MAME source root")
    args = p.parse_args()
    src = (args.source / "src/osd/modules/midi/portmidi.cpp").read_text()
    # Compile the actual class declaration and write() from the checkout.
    # Only the transport boundary is stubbed to record Pm_Write packets.
    cls = src[src.index("class midi_output_pm :"):src.index("int pm_module::init")]
    start = src.index("void midi_output_pm::write(uint8_t data)")
    routine = src[start:src.index("} // anonymous namespace", start)]
    harness = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <vector>
using PortMidiStream = int;
using PmMessage = uint32_t;
struct PmEvent { PmMessage message; int timestamp; };
class midi_output_port { public: virtual ~midi_output_port() = default; virtual void write(uint8_t) = 0; };
static constexpr uint8_t MIDI_SYSEX=0xf0, MIDI_EOX=0xf7;
static std::vector<PmMessage> events;
static constexpr PmMessage Pm_Message(uint8_t a, uint8_t b, uint8_t c) {
    return uint32_t(a) | (uint32_t(b)<<8) | (uint32_t(c)<<16);
}
static int Pm_Write(PortMidiStream*, PmEvent* data, int count) {
    for (int i=0;i<count;++i) events.push_back(data[i].message);
    return 0;
}
'''
    tests = r'''
midi_output_pm::~midi_output_pm() = default;
static void assert_equal(const char* name, const std::vector<PmMessage>& expected) {
    if (events != expected) {
        fprintf(stderr,"FAIL %s: expected %zu events, got %zu\n",name,expected.size(),events.size());
        for(auto v:events) fprintf(stderr,"%08x ",v);
        fputc('\n',stderr); exit(1);
    }
    printf("PASS %s\n",name); events.clear();
}
int main() {
    // Reproduce the observed failure: F0 arrives midway through B5.
    midi_output_pm m(nullptr);
    m.write(0xb5); m.write(0x00);
    std::vector<uint8_t> snapshot = {0xf0,0x7d,0x4d,0x4b,0x53,0x01,0x00,0x01};
    for (int i=0;i<43;++i) snapshot.push_back(uint8_t(i&0x7f));
    snapshot.push_back(0xf7);
    std::vector<PmMessage> packed;
    for (size_t i=0;i<snapshot.size();i+=4) {
        uint32_t v=0;
        for (size_t j=0;j<4 && i+j<snapshot.size();++j) v|=uint32_t(snapshot[i+j])<<(8*j);
        packed.push_back(v);
    }
    for (auto v:snapshot) m.write(v);
    assert_equal("first 52-byte SysEx after incomplete channel message",packed);

    for(auto v:{0x94,0x3c,0xf8,0x64,0x3d,0x50}) m.write(uint8_t(v));
    assert_equal("real-time does not disrupt partial channel or running status",
                 {Pm_Message(0xf8,0,0),Pm_Message(0x94,0x3c,0x64),Pm_Message(0x94,0x3d,0x50)});

    for(auto v:{0xf1,0x10,0x55,0xf3,0x02,0x55,0xf2,0x01,0x02,0x55,0x90,0x40,0x00}) m.write(uint8_t(v));
    assert_equal("system common lengths and running status cancellation",
                 {Pm_Message(0xf1,0x10,0),Pm_Message(0xf3,0x02,0),
                  Pm_Message(0xf2,0x01,0x02),Pm_Message(0x90,0x40,0)});

    for(auto v:{0xf0,0x7d,0x01,0x02,0xf8,0xf7,0x90,0x3c,0x64}) m.write(uint8_t(v));
    assert_equal("short SysEx with interleaved real-time, then channel message",
                 {0x02017df0,Pm_Message(0xf8,0,0),0x000000f7,Pm_Message(0x90,0x3c,0x64)});
}
'''
    with tempfile.TemporaryDirectory(prefix="portmidi-out-test-") as tmp:
        cpp = Path(tmp) / "test.cpp"
        exe = Path(tmp) / "test"
        cpp.write_text(harness + cls + routine + tests)
        subprocess.run(["clang++", "-std=c++20", "-Wall", "-Wextra",
                        str(cpp), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
