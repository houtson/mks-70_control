#include "vcf_panel.hpp"
#include "edit_display.hpp"
#include "vcf_display.hpp"
#include "envelope_display.hpp"
#include "lfo_display.hpp"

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

bool lit(const Frame& f, int x, int y) {
    return f[(y / 8) * 128 + x] & (1 << (y % 8));
}

void labelAt(const Frame& f, int x, int y, std::string_view s, bool inverse = false, int size = 1) {
    for (char c : s) {
        const auto& glyph = echo::font::glyph(c);
        for (int i = 0; i < 5 * size; ++i)
            for (int j = 0; j < 7 * size; ++j)
                assert(lit(f, x + i, y + j) == (bool(glyph[i / size] & (1 << (j / size))) != inverse));
        x += 6 * size;
    }
}

void digitsAt(const Frame& f, int x, int y, std::string_view s, bool large = false) {
    const int factor = large ? 2 : 1;
    for (char c : s) {
        const auto index = std::string_view(bench::block::alphabet).find(c);
        assert(index != std::string_view::npos);
        for (int j = 0; j < 14 * factor; ++j) {
            const auto bits = large ? bench::block::large[index][j] : bench::block::compact[index][j];
            for (int i = 0; i < 10 * factor; ++i)
                assert(lit(f, x+i, y+j) == bool(bits & (1u << i)));
        }
        x += 12 * factor;
    }
}

void filterHeader(const Frame& f, Byte tone, bool res, std::string_view number) {
    labelAt(f, 2, 2, tone == 1 ? "TONE A" : "TONE B", true);
    labelAt(f, 45, 1, "VCF");
    labelAt(f, 45, 13, res ? "RESONANCE" : "CUTOFF");
    digitsAt(f, 105, 4, number);
}

void editScreens() {
    using namespace bench;
    using namespace bench::bindings;
    PanelController panel;
    panel.resetLink(3);
    auto send = [&](Parameter p, int tone, int raw) {
        auto m = vecoven::edit(3, tone, p.address, raw);
        panel.receive(m.bytes, m.length);
    };
    Frame f{};
    panel.selectTarget(Target::A);
    panel.setPosition(VcfEnv.address, 14);
    send(VcfEnv, 1, 83);
    edit::draw(f, Target::A, VcfEnv, panel);
    digitsAt(f, 42, 18, "64", true);
    assert(lit(f, graph::guideX(14), 54) && !lit(f, graph::guideX(83), 56));
    panel.selectTarget(Target::Both);
    edit::draw(f, Target::Both, VcfEnv, panel);
    labelAt(f, 8, 2, "BOTH", true);
    labelAt(f, 2, 23, "A", true);
    labelAt(f, 2, 48, "B", true);
    labelAt(f, 48, 35, "RECALL PATCH");
    digitsAt(f, 12, 19, "64");
    digitsAt(f, 12, 44, "--");
    send(VcfEnv, 2, 43);
    edit::draw(f, Target::Both, VcfEnv, panel);
    digitsAt(f, 12, 44, "33");
    assert(lit(f, 96, 26) && lit(f, 70, 51));
    send(Chorus, 1, 0);
    send(Chorus, 2, 64);
    edit::draw(f, Target::Both, Chorus, panel);
    digitsAt(f, 12, 19, "OFF");
    digitsAt(f, 12, 44, "2");

    // Every paired graph has its own Tone data and fits between the rows.
    constexpr Parameter graphical[]{Cutoff, Resonance, Env1Attack, Env1Decay, Env1Sustain, Env1Release,
                                    Env2Attack, Env2Decay, Env2Sustain, Env2Release, LfoWave, LfoDelay, LfoRate};
    for (auto p : graphical) {
        send(p, 1, 0);
        send(p, 2, 127);
    }
    for (auto p : graphical) {
        edit::draw(f, Target::Both, p, panel);
        for (int y : {26,51}) {
            int count = 0;
            for (int x = 51; x <= 125; ++x) {
                for (int dy = -9; dy <= 9; ++dy) count += lit(f, x, y + dy);
                assert(!lit(f, x, y - 10) && !lit(f, x, y + 10));
            }
            assert(count > 40);
        }
        const auto before = f;
        send(p, 1, 64);
        edit::draw(f, Target::Both, p, panel);
        for (int x = 0; x < 128; ++x)
            for (int y = 41; y < 64; ++y) assert(lit(f,x,y) == lit(before,x,y));
        send(p, 1, 0);
    }
}

void filterPreview() {
    VcfPanel p;
    Frame f;
    p.scan(cutoffOnly(raw(0)), 0, 0);
    settle(p, 32, 1);
    assert(p.paint(40, f));
    labelAt(f, 28, 37, "RECALL PATCH");
    apr(p, 1, 78, 3, 80);
    apr(p, 2, 127, 3, 0);
    assert(p.paint(80, f));
    filterHeader(f, 1, false, "60");
    const Frame pickup = f;
    assert(lit(f, 75, 56) && !lit(f, 77, 56));
    assert(lit(f, 34, 54) && !lit(f, 34, 56) && lit(f, 34, 58)); // Open triangle.
    assert(lit(f, 77, 28) && lit(f, 77, 31)); // Solid peak and dotted cutoff guide.
    // Both plateaus are one pixel thick, including during pickup.
    assert(lit(f, 8, 36) && !lit(f, 8, 37));
    assert(lit(f, 120, 50) && !lit(f, 120, 51));
    bool dotted = false;
    for (int x = 31; x <= 38; ++x)
        for (int y = 28; y < 34; ++y) dotted |= lit(f, x, y);
    assert(dotted && !p.prepare(80).count);

    // Adjacent raw positions can display the same number without pickup.
    settle(p, 77, 90);
    assert(p.paint(130, f) && p.view().pickup == Pickup::Align);
    assert(std::equal(f.begin(), f.begin() + 3 * 128, pickup.begin()));
    assert(!lit(f, 77, 56) && lit(f, 73, 57) && !p.prepare(130).count);
    settle(p, 78, 140);
    assert(p.paint(180, f) && !p.prepare(180).count);
    assert(std::equal(f.begin(), f.begin() + 3 * 128, pickup.begin()));
    assert(lit(f, 77, 56) && !lit(f, 73, 57));
    for (int x = 31; x <= 38; ++x)
        for (int y = 28; y < 34; ++y) assert(!lit(f, x, y));

    // A rack resonance edit changes the peak without moving the cutoff.
    const Byte ipr[]{0xf0,0x41,0x36,2,0x24,0x20,1,0x23,0,0xf7};
    feed(p, ipr, 190);
    assert(p.paint(220, f));
    assert(std::equal(f.begin(), f.begin() + 3 * 128, pickup.begin()));
    assert(!lit(f, 77, 28) && lit(f, 77, 36) && lit(f, 77, 56));
    // Start above the new target, as after a recall with the pot up.
    for (int t = 221; t < 265; ++t) p.scan({raw(78), raw(126), 0}, 0, t, true);
    apr(p, 1, 78, 3, 27);
    for (int t = 265; t < 325; ++t) p.scan({raw(78), raw(127), 0}, 0, t);
    assert(p.paint(325, f) && !p.prepare(325).count);
    filterHeader(f, 1, true, "21");
    assert(lit(f, 8, 36) && !lit(f, 8, 37));
    assert(lit(f, 110, 50) && !lit(f, 110, 51));
    const Frame resPreview = f;
    assert(lit(f, 77, 33) && lit(f, 77, 36)); // Cutoff stays at x=77.
    assert(lit(f, 122, 52) && !lit(f, 124, 52)); // Resonance square below the trace.
    assert(lit(f, 124, 60)); // Final tick at the lowest marker centre.
    assert(lit(f, 122, 24) && !lit(f, 124, 24) && lit(f, 126, 24));
    bool higher = false;
    for (int x = 74; x <= 80; ++x)
        for (int y = 24; y < 32; ++y) higher |= lit(f, x, y);
    assert(higher);
    for (int t = 330; t < 380; ++t) p.scan({raw(78), raw(27), 0}, 0, t);
    assert(p.paint(380, f) && !p.prepare(380).count);
    assert(lit(f, 124, 52) && !lit(f, 122, 24));
    // The upper tip of the vertical scale can reach row 20, just below the header.
    for (int y = 0; y < 20; ++y)
        for (int x = 0; x < 128; ++x) assert(lit(f, x, y) == lit(resPreview, x, y));
    for (int x = 74; x <= 80; ++x)
        for (int y = 24; y < 32; ++y) assert(!lit(f, x, y));
}

void filterHandoff() {
    // Start both pots one step short. Switching at pickup must preserve the
    // live response, even with an incoming echo queued behind the overlay.
    VcfPanel p;
    VcfPanel::Readings adc{raw(77), raw(26), 0};
    p.scan(adc, 0, 0);
    apr(p, 1, 78, 3, 27);
    Frame f{}, cutoff{};
    assert(p.paint(0, f)); // Consume the waiting screen before the first gesture.
    std::array<Byte, 52> echo{0xf0,0x7d,'M','K','S',1,2,1};
    std::fill_n(echo.begin() + 8, 32, 'X');
    echo.back() = 0xf7;
    uint32_t now = 1;
    for (int i = 0; i < 4; ++i) {
        const bool res = i % 2;
        adc[res] = raw((res ? 27 : 78) + i / 2);
        bool painted = false;
        for (int k = 0; k < 90; ++k, ++now) {
            if (i && k == 20) feed(p, echo, now);
            p.scan(adc, 0, now);
            const auto& batch = p.prepare(now);
            if (batch.count) {
                assert(i >= 2);
                expect(batch, 0, 1, res ? 28 : 79, res ? 0x23 : 0x22);
                p.sent(batch.count);
            }
            if (!p.paint(now, f)) continue;
            filterHeader(f, 1, res, res ? "21" : (i < 2 ? "60" : "61"));
            if (i == 0) cutoff = f;
            if (i == 1) {
                for (int y = 24; y < 53; ++y)
                    for (int x = 0; x < 119; ++x) assert(lit(f, x, y) == lit(cutoff, x, y));
                assert(lit(cutoff, 77, 56) && lit(f, 124, 52));
                for (int x = 0; x < 128; ++x) assert(!lit(f, x, 56));
            }
            painted = true;
        }
        assert(painted && p.view().pickup == Pickup::Live);
    }
}

void filterScale() {
    // Check both sides of the graph and a near miss in the same pixel.
    for (int cutoff : {0, 127}) {
        const int axis = cutoff ? 3 : 124;
        for (int value = 0; value < 128; ++value) {
            const int y = 24 + 36 * (127 - value) / 127;
            for (int pot = 0; pot < 128; ++pot) {
                Frame f{};
                bench::vcf::resonanceGuide(f, bench::graph::guideX(cutoff), value, pot, false);
                for (int i = -2; i <= 2; ++i)
                    for (int j = -2; j <= 2; ++j)
                        assert(lit(f, axis + i, y + j) == (std::abs(i) == 2 || std::abs(j) == 2));
                if (pot != value) {
                    const int dir = pot > value ? -1 : 1;
                    bool marker = false;
                    for (int row = y + dir * 3; row >= 20 && row < 64; row += dir)
                        marker |= lit(f, axis + (cutoff ? -2 : 2), row);
                    assert(marker);
                    if (pot == 0) assert(lit(f, axis + (cutoff ? -2 : 2), 63));
                }
            }
        }
    }
}

void envelopeCurves() {
    using namespace bench::envelope;
    // Compare the fast path to the individual V1.06 updates, including
    // exact landings on the peak and quantised tails that stop early.
    for (int rate = 0; rate < 128; ++rate) {
        for (int sustain : {0, 512, 32768, 65024}) {
            const int c = coefficients[rate];
            for (Ramp ramp : {Ramp{0,65535,c}, Ramp{65535,sustain,c}, Ramp{sustain,0,c}}) {
                int end = ramp.from, level = end, steps = 0;
                const int ticks = ramp.advance(end, 65535);
                const bool attack = ramp.from < ramp.to;
                while (level != ramp.to) {
                    const int high = level >> 8;
                    const int factor = attack ? std::min(255, 319 - high)
                                              : std::max(1, high - (ramp.to >> 8));
                    const int delta = c * factor / 256;
                    if (!delta) break;
                    if (attack) level = rate == 0 ? 65535 : std::min(65535, level + delta);
                    else level = std::max(ramp.to, level - delta);
                    ++steps;
                }
                assert(end == level && ticks == steps);
            }
        }
    }
    Frame f{};
    trace(f, {86,88,68,108}, false);
    // One pixel along the sustain plateau, and a connected near-vertical attack.
    assert(lit(f, 70, 35) && !lit(f, 70, 34) && !lit(f, 70, 36));
    f.fill(0);
    trace(f, {0,64,64,64}, false);
    for (int y = 24; y <= 48; ++y) assert(lit(f, 4, y));
}

void envelopePhaseBoxes() {
    using namespace bench::envelope;
    // Attack spans seven then eight pixels. Decay and release collapse
    // onto their neighbours, while zero sustain keeps an unlettered hold box.
    for (int attack : {27, 28}) for (unsigned stage = 0; stage < 4; ++stage) {
        Frame f{};
        const Levels v{attack, 0, 0, 0};
        phaseBoxes(f, points(v), v, stage);
        const int divider = attack == 27 ? 11 : 12;
        for (int y = 24; y < 53; ++y)
            assert(lit(f, divider, y) == (y >= 26 && (50 - y) % 3 == 0));
        for (int y = 53; y <= 63; ++y) for (int x = 0; x < 128; ++x) {
            if (attack == 28 && x >= 6 && x <= 10 && y >= 55 && y <= 61) continue;
            const bool edge = x == 4 || x == divider || x == 86 ||
                              ((y == 53 || y == 63) && x >= 4 && x <= 86);
            const bool fill = (stage == 0 && x > 4 && x < divider) ||
                              (stage == 2 && x > divider && x < 86);
            assert(lit(f, x, y) == (edge || fill));
        }
        if (attack == 28) labelAt(f, 6, 55, "A", stage == 0);
    }
}

void envelopePreview() {
    using namespace bench::bindings;
    constexpr bench::Parameter stages[][4] = {
        {Env1Attack, Env1Decay, Env1Sustain, Env1Release},
        {Env2Attack, Env2Decay, Env2Sustain, Env2Release},
    };
    constexpr const char* labels[]{"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
    constexpr const char* digits[]{"67","48","53","84"};
    constexpr Byte values[]{86,62,68,108};
    constexpr int x[]{28,45,66,117}, y[]{24,35,35,48};
    for (Byte tone : {1,2}) for (unsigned env : {0,1}) for (unsigned i = 0; i < 4; ++i) {
        const auto p = stages[env][i];
        VcfPanel panel(bench::PanelMap{{p,Unused,Unused},{CycleTarget,Chorus},Target(tone)});
        panel.scan(cutoffOnly(raw(0)), 0, 0);
        auto update = [&](Byte part, Byte address, Byte n) {
            const auto m = vecoven::edit(3, part, address, n);
            for (unsigned k = 0; k < m.length; ++k) panel.receive(m.bytes[k], 0);
        };
        // A partial snapshot must not borrow values from the other Tone or envelope.
        for (unsigned j = 0; j < 4; ++j) {
            update(3-tone, stages[env][j].address, 127);
            update(tone, stages[1-env][j].address, 0);
            if (j != (i+1)%4) update(tone, stages[env][j].address, values[j]);
        }
        settle(panel, 10, 1);
        Frame f;
        assert(panel.paint(40, f));
        labelAt(f, 28, 37, "RECALL PATCH");
        update(tone, stages[env][(i+1)%4].address, values[(i+1)%4]);
        assert(panel.paint(80, f) && !panel.prepare(80).count);
        labelAt(f, 2, 2, tone == 1 ? "TONE A" : "TONE B", true);
        labelAt(f, 45, 1, env ? "ENV 2" : "ENV 1");
        labelAt(f, 45, 13, labels[i]);
        digitsAt(f, 105, 4, digits[i]);
        labelAt(f, 14, 55, "A", i == 0);
        labelAt(f, 35, 55, "D", i == 1);
        labelAt(f, 64, 55, "S", i == 2);
        labelAt(f, 100, 55, "R", i == 3);
        assert(lit(f, 0, 0) && lit(f, x[i]-2, y[i]) && !lit(f, x[i], y[i]));
        const Frame before = f;
        settle(panel, values[i], 90);
        assert(panel.view().pickup == Pickup::Live && !panel.prepare(130).count);
        assert(panel.paint(130, f) && lit(f, x[i], y[i]));
        // The marker can reach row 22. Pickup leaves the header and boxes intact.
        for (int row = 0; row < 64; ++row) {
            if (row >= 22 && row < 53) continue;
            for (int col = 0; col < 128; ++col)
                assert(lit(f, col, row) == lit(before, col, row));
        }
        // Dotted pixels disappear, leaving the solid contour.
        bool removed = false;
        for (unsigned k = 3*128; k < f.size(); ++k) removed |= (before[k] & ~f[k]) != 0;
        assert(removed);
        settle(panel, values[i]+1, 140);
        expect(panel.prepare(180), 0, tone, values[i]+1, p.address);
        panel.sent(1);
        panel.receiveError();
        assert(panel.paint(220, f));
        labelAt(f, 28, 37, "RECALL PATCH");
    }
}

void horizontalPickupGuide() {
    using namespace bench::graph;
    for (int value = 0; value < 128; ++value) {
        const int target = guideX(value);
        Frame f{};
        pickupGuide(f, value, 0, true);
        assert(lit(f, target, 56));
        for (int x = 0; x < 128; ++x) assert(!lit(f, x, 59));
        for (int pot = 0; pot < 128; ++pot) {
            f.fill(0);
            pickupGuide(f, value, pot, false);
            for (int i = -2; i <= 2; ++i)
                for (int j = -2; j <= 2; ++j)
                    assert(lit(f, target + i, 56 + j) == (std::abs(i) == 2 || std::abs(j) == 2));
            const int x = guideX(pot);
            if (std::abs(x - target) > 5) {
                assert(lit(f, x, 54) && !lit(f, x, 56) && lit(f, x, 58));
            }
            if (pot != value) {
                const int dir = pot > value ? 1 : -1;
                bool marker = false;
                for (int col = target + dir * 3; col >= 0 && col < 128; col += dir)
                    marker |= lit(f, col, 58);
                assert(marker);
            }
        }
    }
}

void lfoPreview() {
    using namespace bench::bindings;
    for (Byte tone : {1, 2}) {
        VcfPanel panel(bench::PanelMap{{Cutoff, Resonance, VcfEnv}, {CycleTarget, Chorus}, Target(tone)});
        VcfPanel::Readings adc{0, 0, raw(10)};
        panel.scan(adc, 0, 0);
        panel.selectThirdPot(9, adc[2], 40);
        Frame f;
        assert(panel.paint(40, f));
        labelAt(f, 28, 37, "RECALL PATCH");
        auto update = [&](Byte address, Byte n) {
            const auto m = vecoven::edit(3, tone, address, n);
            for (unsigned k = 0; k < m.length; ++k) panel.receive(m.bytes[k], 50);
        };
        update(0x2e, 72);
        update(0x2d, 52);
        assert(panel.paint(80, f));
        labelAt(f, 28, 37, "RECALL PATCH");
        update(0x2c, 127); // Non-canonical feedback in the top waveform band.
        assert(panel.paint(120, f));
        labelAt(f, 2, 2, tone == 1 ? "TONE A" : "TONE B", true);
        labelAt(f, 45, 1, "LFO");
        labelAt(f, 45, 13, "RATE");
        digitsAt(f, 105, 4, "56");
        assert(lit(f, 69, 56) && !lit(f, 71, 56));
        assert(lit(f, 13, 54) && !lit(f, 13, 56) && lit(f, 13, 58));
        const auto before = f;
        auto sameTrace = [&] {
            for (int y = 20; y < 53; ++y)
                for (int x = 0; x < 128; ++x) assert(lit(f, x, y) == lit(before, x, y));
        };
        adc[2] = raw(72);
        for (int t = 121; t < 200; ++t) panel.scan(adc, 0, t);
        assert(panel.paint(200, f) && lit(f, 71, 56) && !lit(f, 13, 58));
        sameTrace();
        panel.selectThirdPot(1, adc[2], 240);
        assert(panel.paint(240, f));
        labelAt(f, 45, 13, "DELAY");
        digitsAt(f, 105, 4, "40");
        assert(lit(f, 51, 56) && !lit(f, 53, 56));
        assert(lit(f, 71, 54) && !lit(f, 71, 56) && lit(f, 71, 58));
        sameTrace();
        adc[2] = raw(52);
        for (int t = 241; t < 320; ++t) panel.scan(adc, 0, t);
        assert(panel.paint(320, f) && lit(f, 53, 56) && !lit(f, 71, 58) && !panel.prepare(320).count);
        for (int x = 0; x < 128; ++x) assert(!lit(f, x, 59));
        sameTrace();
        panel.selectThirdPot(1, adc[2], 360);
        assert(panel.paint(360, f));
        labelAt(f, 45, 13, "WAVE");
        labelAt(f, 93, 4, "TRI", false, 2);
        sameTrace();
        for (int y = 53; y < 64; ++y)
            for (int x = 0; x < 128; ++x) assert(!lit(f, x, y));
        update(0x2c, 32);
        assert(panel.paint(400, f));
        labelAt(f, 93, 4, "SQR", false, 2);
        assert(lit(f, 25, 38) && lit(f, 26, 26) && lit(f, 40, 50));
        update(0x2c, 0);
        assert(panel.paint(440, f));
        labelAt(f, 93, 4, "RND", false, 2);
        assert(lit(f, 26, 29) && !panel.prepare(440).count);
    }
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
        for (unsigned i = 0; i < 3; ++i) {
            const Byte target = 30 + 20 * i;
            assert(p.view(addresses[i]).pickup == Pickup::Align);
            turn(i, target);
            assert(p.view().pickup == Pickup::Live && !p.prepare(now).count);
            Frame actual{};
            assert(p.paint(now, actual));
            if (i < 2) {
                filterHeader(actual, tone, i == 1, i ? "38" : "23");
            } else {
                labelAt(actual, 45, 2, "VCF ENV DEPTH");
                digitsAt(actual, 42, 18, "54", true);
                assert(lit(actual, bench::graph::guideX(target), 56));
            }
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

void envelopeNoiseBurst() {
    // Stationary GP28 near the 109/110 boundary. Two consecutive dips
    // survive the median filter. Neither should wake the panel or send MIDI.
    VcfPanel p;
    Frame frame;
    p.scan({1515, 87, 3519}, 0, 0);
    apr(p, 1, 47, 3, 2, 109);
    assert(p.paint(0, frame));
    unsigned now = 0;
    for (uint16_t depth : {3553, 3541, 3575, 3560, 3493, 3509, 3486, 3579,
                           3541, 3524, 3502, 3461, 3476, 3579, 3518, 3534,
                           3396, 3371, 3555, 3561, 3585, 3537}) {
        p.scan({1515, 87, depth}, 0, ++now);
        assert(p.view(0x25).position == 109);
        assert(!p.prepare(now).count);
        assert(!p.paint(now, frame));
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
    editScreens();
    pickup();
    buttonsAndBoth();
    filterPreview();
    filterHandoff();
    filterScale();
    envelopeCurves();
    envelopePhaseBoxes();
    envelopePreview();
    horizontalPickupGuide();
    lfoPreview();
    threePots();
    simultaneousRelative();
    overlay();
    noiseAndSweep();
    stationaryPot();
    envelopeNoiseBurst();
    fineMoves();
    std::puts("PASS: Pico VCF and envelope controls, MIDI pacing, pickup, OLED timeout and recall");
}
