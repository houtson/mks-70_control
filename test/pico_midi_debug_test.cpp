#include "midi_debug.hpp"
#include "breadboard.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace bench;
using namespace mks70;

static void testIA1() {
    for (int trial = 0; trial < 8; ++trial) {
        MidiMailbox box{};
        MidiDebug debug(box);
        VcfPanel panel(bindings::breadboard);
        MidiFrame cmd{};
        debug.start();
        assert(!debug.service(panel,true,1,&cmd) && !cmd.length);
        if (trial == 0) { panel.receiveError(); debug.receiveError(); }
        panel.scan({},0,1);
        panel.scan({},1,2);
        panel.scan({},1,20);
        assert(panel.target() == Target::B);
        box.request = MidiDebug::loadIA1;
        if (trial == 5) box.total = 1;
        const bool active = debug.service(panel,trial != 6,trial == 7 ? 10000 : 100,&cmd);
        assert(panel.target() == (trial >= 5 ? Target::B : Target::A));
        if (trial >= 5) {
            assert(!active && cmd.length == 0);
            assert(box.status == (trial == 6 ? MidiDebug::Busy : MidiDebug::Stale));
            continue;
        }
        assert(active && cmd.length == 2 && cmd.bytes[0] == 0xc2 && cmd.bytes[1] == 0);
        debug.outgoing(cmd.bytes,cmd.length,100);
        cmd = {};
        assert(debug.service(panel,true,101,&cmd) && !cmd.length);
        auto frame = [&](int part, bool apr, Byte value) {
            Byte data[67]{0xf0,0x41,Byte(apr ? 0x35 : 0x34),2,0x24,
                          Byte(part ? 0x20 : 0x30),Byte(part ? part : 1)};
            data[apr ? 7+0x22 : 7] = value;
            const int length = apr ? (part ? 67 : 61) : 10;
            data[length-1] = 0xf7;
            for (int i = 0; i < length; ++i) {
                panel.receive(data[i],150);
                debug.incoming(data[i],150);
            }
        };
        frame(0,false,trial == 1 ? 1 : 0);
        frame(0,true,0);
        frame(1,false,82);
        frame(1,true,65);
        if (trial == 2) frame(0,false,1);
        if (trial == 3) { panel.receiveError(); debug.receiveError(); }
        frame(2,false,38);
        if (trial != 4) frame(2,true,44);
        assert(!debug.service(panel,true,trial == 4 ? 3100 : 200,&cmd));
        assert(box.reply == box.request && !cmd.length);
        assert(box.status == (trial == 0 ? MidiDebug::Loaded :
                              trial == 4 ? MidiDebug::Timeout : MidiDebug::Interrupted));
        if (trial == 0) {
            assert(box.cutoffA == 512 + 65 && box.cutoffB == 512 + 44);
            ssd1309::Frame actual{}, expected{};
            assert(panel.paint(201,actual));
            echo::Snapshot screen{};
            std::memcpy(screen.glyphs.data(),"      I-A1      " "  TONE DATA IN  ",32);
            echo::render(screen,true,expected);
            assert(actual == expected);
        }
        if (trial == 4) assert(!box.cutoffB);
        assert(!debug.service(panel,true,3200,&cmd) && !cmd.length && !panel.pending());
    }
}

int main() {
    testIA1();
    MidiMailbox box{};
    MidiDebug debug(box);
    VcfPanel panel(bindings::breadboard);
    panel.scan({2512,512,640},0,0);
    debug.start();
    assert(box.signature == 0x4d4b5303);
    assert(!debug.service(panel,true,0) && !panel.pending());
    auto receive = [&](Byte b) { panel.receive(b,1); debug.incoming(b,1); };
    const auto b = vecoven::edit(3,2,0x22,68);
    for (int i = 0; i < b.length; ++i) { receive(0xf8); receive(b.bytes[i]); }
    assert(box.total == 1 && !std::memcmp(box.events[0].data,b.bytes,10));
    for (auto invalid : {0xa1014e80u,0xa101804eu,0xa2014e01u,0xa1014e4eu}) {
        box.request = invalid;
        assert(!debug.service(panel,true,1) && box.status == MidiDebug::Invalid && !panel.pending());
    }
    box.request = 0xa1014e28;
    assert(!debug.service(panel,false,1) && box.status == MidiDebug::Busy);
    box.request = 0xa1024e28;
    auto send = [&](uint32_t now, int value, Byte address = 0x22) {
        const auto& batch = panel.prepare(now);
        const Byte expected[]{0xf0,0x41,0x36,2,0x24,0x20,1,address,Byte(value),0xf7};
        assert(batch.count == 1 && !std::memcmp(expected,batch.messages[0],10));
        debug.outgoing(batch.messages[0],10,now);
        panel.sent(1);
    };
    assert(debug.service(panel,true,2));
    send(2,40);
    assert(debug.service(panel,true,1201) && !panel.pending());
    assert(debug.service(panel,true,1202));
    send(1202,78);
    assert(box.reply == box.request && box.status == MidiDebug::Restored);
    assert(!debug.service(panel,true,1300) && !panel.pending());
    assert(box.cutoffA == 256 + 78 && box.cutoffB == 512 + 68);
    assert(panel.view(0x22).position == 78 && panel.view(0x22).pickup == Pickup::Align);
    box.request = 0xa1035028;
    assert(!debug.service(panel,true,1301) && box.status == MidiDebug::Stale);
    box.request = 0xa1044e64;
    assert(debug.service(panel,true,1310));
    send(1310,100);
    for (Byte data : {0xf0,0x41,0x34,2,0x24,0x30,1,0,0,0xf7}) receive(data);
    assert(!debug.service(panel,true,3000) && box.status == MidiDebug::Interrupted);
    assert(!panel.pending() && box.reply == box.request);
    uint32_t start = 0xfffffc00u; // Include millisecond counter rollover.
    for (unsigned period : {250u,100u,50u,25u,12u}) {
        box.request = 0xa2014e00 | period;
        unsigned edits = 0;
        for (unsigned elapsed = 0; elapsed <= 9 * period + 1200; ++elapsed) {
            const auto now = start + elapsed;
            assert(debug.service(panel,true,now));
            assert(debug.sweeping() == (edits < 10));
            if (edits < 10 && elapsed == edits * period) {
                send(now,10 * (++edits));
            } else if (elapsed == 9 * period + 1200) {
                send(now,78);
            } else assert(!panel.pending());
        }
        assert(edits == 10 && box.reply == box.request && box.status == MidiDebug::Restored);
        assert(!debug.sweeping() && !debug.service(panel,true,start + 4000));
        start += 5000;
    }
    box.request = 0xa2014e0b;
    assert(!debug.service(panel,true,start) && box.status == MidiDebug::Invalid);
    box.request = 0xa2024e0c;
    assert(debug.service(panel,true,start));
    send(start,10);
    for (Byte data : {0xf0,0x41,0x34,2,0x24,0x30,1,0,0,0xf7}) receive(data);
    assert(!debug.service(panel,true,start + 12) && box.status == MidiDebug::Interrupted);
    assert(!panel.pending());
    box.request = 0xa3034e24;
    assert(!debug.service(panel,true,start+20) && box.status == MidiDebug::Invalid);
    for (Byte address : {0x22,0x23,0x25}) {
        start += 35000;
        box.request = 0xa3044e00 | address;
        for (unsigned i = 0; i < 128; ++i) {
            const auto now = start + 250 * i;
            assert(debug.service(panel,true,now));
            send(now, (i*4)%128 + i/32,address);
            assert(debug.service(panel,true,now+249) && !panel.pending());
        }
        assert(debug.service(panel,true,start+32950));
        send(start+32950,78,address);
        assert(box.status == MidiDebug::Restored && box.reply == box.request);
        assert(panel.view(address).tones[0].value == 78);
    }
    assert(box.events[(box.total - 1) % MidiMailbox::capacity].serial == box.total);
    std::puts("PASS: SWD commands, idle, no duplicate, Tone A only, automatic restore, recall, trace wrap");
}
