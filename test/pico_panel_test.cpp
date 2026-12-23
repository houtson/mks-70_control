#include "breadboard.hpp"
#include "vcf_panel.hpp"

#include <cassert>
#include <cstdio>

using namespace mks70;
using namespace bench;
using namespace bench::bindings;

namespace {
constexpr PanelMap groups[]{
    {{Cutoff, Resonance, VcfEnv}, {Chorus, Hpf}},
    {{Dco1Coarse, Dco1Lfo, Dco1Env}, {Dco1Range, Dco1Wave}},
    {{Dco2Coarse, Dco2Fine, Dco2Lfo}, {Dco2Range, Dco2Wave}},
    {{Mix1, Mix2, MixEnv}, {MixDynamics, MixMode}},
    {{VcfLfo, VcfKey, VcaLevel}, {VcfDynamics, VcfMode}},
    {{LfoDelay, LfoRate, Dco2Env}, {LfoWave, CrossMod}},
    {{Env1Attack, Env1Decay, Env1Sustain}, {Env1Key, DcoDynamics}},
    {{Env2Attack, Env2Decay, Env2Sustain}, {Env2Key, DcoMode}},
    {{Env1Release, Env2Release, Unused}, {VcaMode, VcaDynamics}},
};

constexpr bool coverage() {
    unsigned counts[128]{};
    for (const auto& group : groups) {
        if (!group.valid()) return false;
        for (auto p : group.pots) ++counts[p.address];
        for (auto p : group.buttons) ++counts[p.address];
    }
    for (const auto& def : controls)
        if (counts[def.address] != 1) return false;
    return true;
}
static_assert(coverage());
static_assert(!PanelMap{{Chorus, Unused, Unused}, {CycleTarget, Hpf}}.valid());
static_assert(!PanelMap{{Cutoff, Cutoff, Unused}, {CycleTarget, Hpf}}.valid());
static_assert(!PanelMap{{Cutoff, Unused, Unused}, {Hpf, Hpf}}.valid());
static_assert(!PanelMap{{Cutoff, Unused, Unused}, {CycleTarget, VcfEnv}}.valid());

constexpr uint16_t raw(int value) { return value * 32 + 16; }

struct Rig {
    VcfPanel panel;
    VcfPanel::Readings adc{raw(30), raw(30), raw(30)};
    uint32_t now = 0;

    explicit Rig(PanelMap map, Byte held = 0) : panel(map) { scan(held); }
    void scan(Byte mask, unsigned ms = 1) {
        for (unsigned i = 0; i < ms; ++i) panel.scan(adc, mask, now++);
    }
    void tap(Byte mask) { scan(mask, 16); scan(0, 16); }
    void rack(Byte tone, Parameter p, Byte value) {
        const auto msg = vecoven::edit(3, tone, p.address, value);
        for (unsigned i = 0; i < msg.length; ++i) panel.receive(msg.bytes[i], now);
    }
    void snapshot(Byte tone) {
        std::array<Byte, 67> msg{0xf0,0x41,0x35,2,0x24,0x20,tone};
        for (const auto& def : controls) msg[7 + def.address] = def.choices ? 0 : 30;
        msg.back() = 0xf7;
        for (Byte b : msg) panel.receive(b, now);
    }
    Byte leds(unsigned button) { return panel.optionLeds(button, now); }
    void quiet() { assert(panel.prepare(now).count == 0); }
    void send(Parameter p, Byte value) {
        const auto& batch = panel.prepare(now);
        assert(batch.count == (panel.target() == Target::Both ? 2 : 1));
        for (unsigned i = 0; i < batch.count; ++i) {
            const auto* msg = batch.messages[i];
            const Byte tone = panel.target() == Target::B ? 2 : 1 + i;
            assert(msg[3] == 2 && msg[6] == tone && msg[7] == p.address && msg[8] == value);
        }
        panel.sent(batch.count);
    }
};

void allControls() {
    for (auto map : groups) for (auto target : {Target::A, Target::B, Target::Both}) {
        map.start = target;
        Rig r(map);
        r.snapshot(1);
        r.snapshot(2);
        r.quiet();
        for (unsigned i = 0; i < map.pots.size(); ++i) {
            const auto p = map.pots[i];
            r.adc[i] = raw(31);
            r.scan(0, 80);
            if (!p.address) { r.quiet(); continue; }
            auto v = r.panel.view(p.address);
            assert(v.position == 31);
            for (int t = 0; t < 2; ++t) {
                assert(v.tones[t].value == 30 && v.tones[t].source == Source::Rack);
                assert(v.pending[t] == ((int(target) & (1 << t)) ? 31 : -1));
            }
            r.send(p, 31);
            v = r.panel.view(p.address);
            for (int t = 0; t < 2; ++t) {
                const bool selected = int(target) & (1 << t);
                assert(v.tones[t].source == (selected ? Source::Sent : Source::Rack));
                assert(v.tones[t].value == (selected ? 31 : 30) && v.pending[t] == -1);
            }
            r.rack(1, p, 86);
            v = r.panel.view(p.address);
            assert(v.position == 31 && v.tones[0].source == Source::Rack && v.tones[0].value == 86);
            if (target == Target::A) assert(v.pickup == Pickup::Align);
            if (target == Target::B) assert(v.pickup == Pickup::Live);
            r.quiet();
        }
        for (unsigned i = 0; i < map.buttons.size(); ++i) {
            const auto p = map.buttons[i];
            const auto& def = *p.definition();
            assert(r.leds(i) == 1);
            for (int n = 1; n <= def.choices; ++n) {
                const int choice = n % def.choices;
                r.tap(1 << i);
                assert(r.leds(i) == (1 << choice));
                r.send(p, choice * def.stride);
                ssd1309::Frame frame;
                r.scan(0, 35);
                assert(r.panel.paint(r.now, frame));
                assert(r.leds(i) == (1 << choice));
                r.quiet();
            }
        }
    }
}

void targetsAndFeedback() {
    Rig r({{Cutoff, Resonance, VcfEnv}, {CycleTarget, Chorus}}, 3);
    r.rack(1, Chorus, 32);
    r.scan(3, 60);
    r.scan(0, 16);
    assert(r.panel.target() == Target::A && r.leds(1) == 2);
    r.tap(1);
    assert(r.panel.target() == Target::B && !r.leds(1));
    r.tap(2); // Unknown B
    r.tap(1);
    r.tap(2); // Both, still missing B
    r.quiet();
    assert(r.panel.target() == Target::Both && !r.leds(1));
    r.rack(2, Chorus, 0);
    assert(r.leds(1) == 3);
    r.scan(2, 5);
    r.scan(0, 5);
    r.scan(2, 1000);
    assert(r.leds(1) == 4);
    r.send(Chorus, 64);
    r.scan(0, 16);
    r.rack(1, Chorus, 64);
    auto v = r.panel.view(Chorus.address);
    assert(v.tones[0].source == Source::Rack && v.tones[1].source == Source::Sent);
    r.tap(2);
    r.tap(2); // Two accepted presses before next send, from 2 through Off to 1
    assert(r.leds(1) == 2);
    r.send(Chorus, 32);
    r.tap(2);
    r.rack(2, Chorus, 0); // Different rack value cancels a pending pair
    r.quiet();
    assert(r.leds(1) == 3);
    r.tap(3); // Target takes priority
    assert(r.panel.target() == Target::A && r.leds(1) == 2);
    r.quiet();
    r.tap(2);
    const Byte pgr[]{0xf0,0x41,0x34,2,0x24,0x20,1,0,0,0xf7};
    for (auto b : pgr) r.panel.receive(b, r.now);
    r.quiet();
    assert(!r.leds(1));
    r.tap(1);
    assert(r.leds(1) == 1); // B survived A-only recall
    r.tap(2);
    r.panel.receiveError();
    r.quiet();
    assert(!r.leds(1));
}

void mixedOptions() {
    Rig r({{Cutoff, Resonance, VcfEnv}, {Hpf, Chorus}, Target::Both});
    r.rack(1, Chorus, 32);
    r.rack(2, Chorus, 0);
    r.rack(1, Hpf, 0);
    r.rack(2, Hpf, 96);
    r.now = 0xffffff00; // Check the flash phase across clock rollover too.
    assert(r.leds(1) == 3 && r.leds(0) == 9);
    r.now += 499;
    assert(r.leds(1) == 3);
    r.now++;
    assert(r.leds(1) == 2 && r.leds(0) == 1);
    r.now += 500;
    assert(r.leds(1) == 3 && r.leds(0) == 9);
    r.now += 500;
    assert(r.leds(1) == 2);
    r.quiet();
    r.tap(2); // B is dark, but the shared next choice is still A + 1.
    assert(r.leds(1) == 4);
    r.send(Chorus, 64);
    r.now += 500;
    assert(r.leds(1) == 4);
    r.rack(2, Hpf, 0);
    assert(r.leds(0) == 1);
    r.now += 500;
    assert(r.leds(0) == 1);
    r.rack(2, Hpf, 32);
    assert(r.leds(0) == 3);
    r.quiet();
}

void pickupAfterTargetChange() {
    Rig r({{Cutoff, Resonance, VcfEnv}, {CycleTarget, Chorus}});
    r.snapshot(1);
    r.snapshot(2);
    r.rack(2, Cutoff, 90);
    r.rack(2, Resonance, 10);
    auto turn = [&](unsigned pot, int position) {
        r.adc[pot] = raw(position);
        r.scan(0, 100);
    };
    turn(0, 40);
    r.send(Cutoff, 40);
    turn(1, 45); // Still queued on A when the target changes.
    assert(r.panel.view(Resonance.address).pending[0] == 45);
    r.tap(1);
    r.quiet();
    assert(r.panel.target() == Target::B);
    for (auto p : {Cutoff, Resonance, VcfEnv})
        assert(r.panel.view(p.address).pickup == Pickup::Align);
    turn(0, 60);
    assert(r.panel.view().position == 60 && r.panel.view().tones[1].value == 90);
    assert(r.panel.view().pickup == Pickup::Align);
    ssd1309::Frame frame;
    assert(r.panel.paint(r.now, frame));
    r.quiet();
    turn(0, 90);
    assert(r.panel.view().pickup == Pickup::Live);
    assert(r.panel.view(Resonance.address).pickup == Pickup::Align);
    r.quiet();
    turn(0, 91);
    r.send(Cutoff, 91);
    r.tap(1);
    r.tap(1);
    assert(r.panel.target() == Target::A);
    turn(0, 55);
    assert(r.panel.view().pickup == Pickup::Align && r.panel.view().tones[0].value == 40);
    r.quiet();
    turn(0, 40);
    assert(r.panel.view().pickup == Pickup::Live);
    r.quiet();
    turn(0, 39);
    r.send(Cutoff, 39);
    assert(r.panel.view().tones[1].value == 91);
}

void independentButtons() {
    Rig r(groups[0]);
    r.snapshot(1);
    r.adc[0] = raw(50);
    r.scan(0, 50);
    r.scan(1, 8);
    r.scan(3, 8);
    assert(r.leds(0) == 2 && r.leds(1) == 1);
    r.scan(3, 8);
    assert(r.leds(0) == 2 && r.leds(1) == 2);
    r.send(Cutoff, 50);
    r.scan(0, 16);
    r.send(Hpf, 32);
    r.scan(0, 16);
    r.send(Chorus, 32);
    r.quiet();
}
} // namespace

int main() {
    allControls();
    targetsAndFeedback();
    mixedOptions();
    pickupAfterTargetChange();
    independentButtons();
    std::puts("PASS: 44 panel bindings on A/B/Both, selector LEDs, provenance and recovery");
}
