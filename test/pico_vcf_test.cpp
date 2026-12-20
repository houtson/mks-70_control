#include "vcf_panel.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <random>
#include <string_view>

using namespace mks70;
using bench::VcfPanel;
using ssd1309::Frame;

namespace {
constexpr uint16_t raw(int position) { return position * 32 + 16; }

VcfPanel::Readings cutoffOnly(int adc) { return {static_cast<uint16_t>(adc), 0, 0}; }

template <typename Message>
void feed(VcfPanel& p, const Message& bytes, uint32_t time = 0) {
    for (auto byte : bytes) {
        p.receive(0xf8, time);
        p.receive(byte, time);
    }
}

void apr(VcfPanel& p, Byte tone, Byte value, Byte channel = 3, Byte resonance = 0, Byte depth = 0) {
    std::array<Byte, 67> msg{0xf0, 0x41, 0x35, Byte(channel - 1), 0x24, 0x20, tone};
    msg[7 + 0x22] = value;
    msg[7 + 0x23] = resonance;
    msg[7 + 0x24] = 117; // LFO depth, never assigned to a pot.
    msg[7 + 0x25] = depth;
    msg.back() = 0xf7;
    feed(p, msg);
}

void button(VcfPanel& p, int position, Byte mask, uint32_t now) {
    p.scan(cutoffOnly(raw(position)), mask, now);
    p.scan(cutoffOnly(raw(position)), mask, now + 15);
}

void settle(VcfPanel& p, int position, uint32_t now) {
    for (unsigned i = 0; i < 36; ++i) p.scan(cutoffOnly(raw(position)), 0, now + i);
    assert(p.view().position == position);
}

void expect(const EditBatch& batch, unsigned index, Byte tone, Byte value, Byte address = 0x22) {
    const Byte message[] = {0xf0,0x41,0x36,2,0x24,0x20,tone,address,value,0xf7};
    assert(index < batch.count);
    assert(std::equal(std::begin(message), std::end(message), batch.messages[index]));
}

void pickup() {
    VcfPanel p;
    p.scan(cutoffOnly(raw(12)), 0, 0);
    assert(p.target() == Target::A && p.prepare(0).count == 0);
    apr(p, 1, 60, 4);
    settle(p, 21, 1);
    assert(p.view().pickup == Pickup::Waiting && !p.prepare(40).count);
    apr(p, 1, 60);
    assert(p.view().pickup == Pickup::Align);
    settle(p, 59, 50);
    assert(!p.prepare(90).count);
    settle(p, 60, 100);
    assert(p.view().pickup == Pickup::Live && !p.prepare(140).count);
    settle(p, 61, 150);
    const auto& single = p.prepare(190);
    assert(single.count == 1);
    expect(single, 0, 1, 61);
    p.sent(1);
    assert(p.view().tones[0].source == Source::Sent);

    // Coalescing and a real tone change during the 12 ms pacing window.
    p.scan(cutoffOnly(raw(100)), 0, 192);
    assert(!p.prepare(201).count);
    const Byte ipr[] = {0xf0,0x41,0x36,2,0x24,0x20,1,0x22,33,0xf7};
    feed(p, ipr);
    assert(!p.prepare(202).count && p.view().pickup == Pickup::Align);
    assert(p.view().tones[0].value == 33);
    const Byte pgr[] = {0xf0,0x41,0x34,2,0x24,0x30,1,1,0,0xf7};
    feed(p, pgr);
    assert(p.view().pickup == Pickup::Waiting);
    settle(p, 0, 220);
    assert(!p.prepare(260).count);
}

void buttonsAndBoth() {
    VcfPanel p;
    apr(p, 1, 40);
    p.scan(cutoffOnly(raw(64)), 0, 0);
    p.scan(cutoffOnly(raw(64)), 2, 1);
    p.scan(cutoffOnly(raw(64)), 0, 5);
    p.scan(cutoffOnly(raw(64)), 2, 8);
    p.scan(cutoffOnly(raw(64)), 2, 22);
    assert(p.target() == Target::A);
    p.scan(cutoffOnly(raw(64)), 2, 23);
    assert(p.target() == Target::B && p.view().pickup == Pickup::Waiting);
    button(p, 64, 3, 30);
    button(p, 64, 1, 50);
    button(p, 64, 0, 70);
    assert(p.target() == Target::Both && !p.prepare(90).count);
    settle(p, 65, 100);
    assert(p.view().pickup == Pickup::Waiting && !p.prepare(140).count);
    apr(p, 2, 125);
    assert(p.view().pickup == Pickup::Relative && !p.prepare(145).count);
    settle(p, 70, 150);
    const auto& both = p.prepare(190);
    assert(both.count == 2);
    expect(both, 0, 1, 45);
    expect(both, 1, 2, 127);
    p.sent(2);
    button(p, 70, 2, 200);
    button(p, 70, 0, 220);
    assert(p.target() == Target::B && p.view().pickup == Pickup::Align);
    settle(p, 127, 240);
    assert(!p.prepare(280).count);
    settle(p, 126, 290);
    const auto& b = p.prepare(330);
    assert(b.count == 1);
    expect(b, 0, 2, 126);
    p.sent(1);
    button(p, 126, 1, 340);
    assert(p.target() == Target::A && p.view().pickup == Pickup::Align);
    assert(!p.prepare(360).count);
    p.receiveError();
    assert(p.view().pickup == Pickup::Waiting);

    // A sweep ending during the button debounce must not bleed into Both.
    VcfPanel moving;
    moving.scan(cutoffOnly(raw(0)), 0, 0);
    apr(moving, 1, 30);
    apr(moving, 2, 80);
    moving.scan(cutoffOnly(raw(20)), 3, 10);
    moving.scan(cutoffOnly(raw(90)), 3, 26);
    settle(moving, 90, 27);
    assert(moving.target() == Target::Both && !moving.prepare(70).count);
}

void threePots() {
    for (Byte tone : {1, 2}) {
        VcfPanel p;
        VcfPanel::Readings adc{raw(29), raw(49), raw(69)};
        p.scan(adc, 0, 0);
        apr(p, tone, 30, 3, 50, 70);
        p.scan(adc, tone, 1);
        p.scan(adc, tone, 16);
        p.scan(adc, 0, 17);
        p.scan(adc, 0, 32);
        assert(!p.prepare(32).count);
        uint32_t now = 33;
        auto turn = [&](unsigned input, int value) {
            adc[input] = raw(value);
            for (int i = 0; i < 60; ++i) p.scan(adc, 0, now++);
            assert(p.view().position == value);
        };
        constexpr Byte addresses[] = {0x22, 0x23, 0x25};
        constexpr std::string_view labels[] = {"CUTOFF", "RESONANCE", "ENV DEPTH"};
        for (unsigned i = 0; i < 3; ++i) {
            const Byte target = 30 + 20 * i;
            assert(p.view(addresses[i]).pickup == Pickup::Align);
            turn(i, target);
            assert(p.view().pickup == Pickup::Live && !p.prepare(now).count);
            Frame actual, expected{};
            assert(p.paint(now, actual));
            // The P in POT has a one-pixel stem. The next column is clear below its bowl.
            assert(actual[3 * 128 + 1] == 0xff && actual[3 * 128 + 2] == 0x03);
            unsigned x = 128 - 8 * labels[i].size();
            for (char c : labels[i]) {
                echo::drawGlyph(expected, x + 1, c, 1);
                x += 8;
            }
            for (unsigned page : {0, 128})
                assert(std::equal(expected.begin() + page + 56, expected.begin() + page + 128,
                                  actual.begin() + page + 56));
            turn(i, target + 1);
            const auto& batch = p.prepare(now);
            assert(batch.count == 1);
            expect(batch, 0, tone, target + 1, addresses[i]);
            p.sent(1);
        }
        const Byte ipr[] = {0xf0,0x41,0x36,2,0x24,0x20,tone,0x23,10,0xf7};
        feed(p, ipr, now);
        assert(p.view(0x22).pickup == Pickup::Live);
        assert(p.view(0x23).pickup == Pickup::Align);
        assert(p.view(0x25).pickup == Pickup::Live);
        assert(!p.prepare(now + 12).count);
    }
}

void simultaneousRelative() {
    VcfPanel p;
    VcfPanel::Readings adc{raw(20), raw(60), raw(90)};
    p.scan(adc, 0, 0);
    apr(p, 1, 30, 3, 50, 70);
    apr(p, 2, 40, 3, 60, 80);
    p.scan(adc, 3, 1);
    p.scan(adc, 3, 16);
    p.scan(adc, 0, 17);
    p.scan(adc, 0, 32);
    assert(p.target() == Target::Both && !p.prepare(32).count);
    for (unsigned t = 33; t < 100; ++t) p.scan({raw(25), raw(50), raw(110)}, 0, t);
    const auto pair = [&](unsigned now, Byte address, Byte a, Byte b) {
        if (now > 100) assert(!p.prepare(now - 1).count);
        const auto& batch = p.prepare(now);
        assert(batch.count == 2);
        expect(batch, 0, 1, a, address);
        expect(batch, 1, 2, b, address);
        p.sent(2);
    };
    pair(100, 0x22, 35, 45);
    pair(112, 0x23, 40, 50);
    pair(124, 0x25, 90, 100);
    assert(!p.prepare(136).count);
}

void overlay() {
    VcfPanel p;
    Frame frame, expected, local;
    constexpr uint32_t t = 0xffffff00;
    assert(p.paint(t, frame));
    p.scan(cutoffOnly(raw(20)), 0, t);
    button(p, 20, 1, t + 50);
    assert(p.paint(t + 65, local) && local != frame);
    std::array<Byte, 52> msg{0xf0,0x7d,'M','K','S',1,2,1};
    std::fill_n(msg.begin() + 8, 32, ' ');
    msg.back() = 0xf7;
    msg[8] = 'X';
    feed(p, msg, t + 100);
    msg[8] = 'Y';
    msg[50] = 8;
    feed(p, msg, t + 1000);
    assert(!p.paint(t + 65 + VcfPanel::overlayMs - 1, frame));
    assert(p.paint(t + 65 + VcfPanel::overlayMs, frame));
    echo::Snapshot snapshot;
    assert(echo::decode(msg.data(), msg.size(), snapshot));
    echo::render(snapshot, true, expected);
    assert(frame == expected);
    assert(!p.prepare(t + 1900).count);
}

void noiseAndSweep() {
    VcfPanel p;
    p.scan(cutoffOnly(2048), 0, 0);
    apr(p, 1, 64);
    for (unsigned i = 1; i < 3000; ++i) {
        p.scan(cutoffOnly(2048 + int(i % 21) - 10), 0, i);
        assert(!p.prepare(i).count);
    }
    assert(p.view().position == 64);
    unsigned last = 0, count = 0;
    for (unsigned i = 0; i < 220; ++i) {
        unsigned now = 3000 + i;
        p.scan(cutoffOnly(std::min(4095u, 2048 + 16 * i)), 0, now);
        const auto& batch = p.prepare(now);
        if (!batch.count) continue;
        assert(batch.count == 1 && now - last >= 12);
        expect(batch, 0, 1, p.view().position);
        p.sent(1);
        last = now;
        ++count;
    }
    assert(count > 5 && p.view().tones[0].value == 127);
}

void stationaryPot() {
    // At each phase of a 32-count MIDI bin, neither ADC noise nor an
    // isolated spike should create a MIDI edit or bring the overlay back.
    std::mt19937 random(73);
    for (int offset = 0; offset < 32; ++offset) {
        VcfPanel p;
        Frame frame;
        const int start = 2048 + offset;
        const auto readings = [=](int noise) -> VcfPanel::Readings {
            return {uint16_t(start + noise), uint16_t(start - 1024 - noise),
                    uint16_t(start + 1024 + noise)};
        };
        p.scan(readings(0), 0, 0);
        apr(p, 1, 64, 3, 32, 96);
        assert(p.paint(0, frame));
        for (unsigned i = 1; i <= 4000; ++i) {
            int noise = int(random() % 129) - 64;
            if (i <= 1000) noise = (i / 10) % 2 ? -48 : 48;
            else if (i <= 2000) noise = i % 33 == 0 ? 200 : 0;
            p.scan(readings(noise), 0, i);
            assert(p.view().position == 64);
            assert(!p.prepare(i).count);
            assert(!p.paint(i, frame));
        }
    }
}

void fineMoves() {
    // A one-step adjustment in either direction still gets through.
    std::mt19937 random(123);
    bench::ResponsivePot pot;
    uint32_t now = 0;
    for (int direction : {-1, 1}) {
        pot.reset(raw(64));
        for (int n = 1; n <= 63; ++n) {
            const int target = 64 + direction * n;
            for (int i = 0; i < 120; ++i) {
                const int noise = int(random() % 33) - 16;
                const int next = pot.update(raw(target) + noise, now++);
                assert(next == target || next == target - direction);
            }
            assert(pot.position() == target);
        }
    }
    // A quick sweep does not wait for the 40-scan average.
    pot.reset(0);
    assert(pot.update(4095, now++) == 0);
    assert(pot.update(4095, now++) == 127);
    for (int i = 0; i < 8; ++i) pot.update(0, now++);
    assert(pot.position() == 0);
}
} // namespace

int main() {
    pickup();
    buttonsAndBoth();
    threePots();
    simultaneousRelative();
    overlay();
    noiseAndSweep();
    stationaryPot();
    fineMoves();
    std::puts("PASS: Pico VCF controls, MIDI pacing, pickup, OLED timeout and recall");
}
