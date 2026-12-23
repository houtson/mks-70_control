#include "controller.hpp"
#include "panel_io.hpp"

#include <cassert>
#include <cstring>
#include <initializer_list>

using namespace mks70;

static void physicalManual() {
    for (auto target : {Target::A, Target::B}) {
        PanelController panel;
        panel.selectTarget(target);
        const Byte tone = static_cast<Byte>(target);
        const auto source = ManualSource::PhysicalPanel;
        Byte apr[67]{0xf0,0x41,0x35,0,0x24,0x20,tone};
        apr[66] = 0xf7;
        for (const auto& def : controls)
            apr[7 + def.address] = def.choices ? (def.choices - 1) * def.stride + 1 : 105;
        panel.receive(apr, sizeof apr);
        panel.setPosition(0x22, 12);
        assert(!panel.startManual(source)); // A partial panel must never send defaults.
        for (const auto& def : controls)
            if (!def.choices) panel.setPosition(def.address, def.address);
        panel.invalidate(target);
        assert(!panel.startManual(source)); // Missing selector states.
        panel.receive(apr, sizeof apr);
        assert(panel.nudge(0x22, 1)); // Relative edits cannot move the physical knob.
        panel.move(0x2b, 32); // The LED already previews this queued selection.
        assert(panel.startManual(source));
        panel.selectTarget(target == Target::A ? Target::B : Target::A);
        panel.setPosition(0x22, 99);
        for (unsigned i = 0; i < controlCount; ++i) {
            const auto& def = controls[i];
            const auto& batch = panel.prepareEdits(i * 12);
            const auto* msg = batch.messages[0];
            const int expected = def.address == 0x2b ? 32 :
                def.choices ? (def.choices - 1) * def.stride : def.address;
            assert(batch.count == 1 && msg[6] == tone && msg[7] == def.address && msg[8] == expected);
            panel.completeEdits(1);
        }
        assert(!panel.hasPending());
        panel.selectTarget(Target::Both);
        assert(!panel.startManual(source));
    }
}

int main() {
    physicalManual();
    PanelController panel;
    panel.resetLink(3);
    panel.move(0x22, 20);
    assert(panel.prepareEdits(0).count == 0);
    panel.move(0x2B, 127); // No fourth chorus position.
    assert(panel.prepareEdits(0).count == 0);

    const Byte aprEdits[] = {0xF0, 0x41, 0x36, 2, 0x24, 0x20, 1, 0x22, 60, 0x23, 80, 0xF7};
    assert(panel.receive(aprEdits, sizeof aprEdits).kind == FeedbackKind::Edit);
    panel.move(0x22, 60);
    panel.move(0x22, 65);
    panel.move(0x23, 40);
    assert(panel.prepareEdits(0).count == 1);
    panel.completeEdits(1);
    assert(panel.prepareEdits(12).count == 0); // Resonance remains below pickup.
    assert(panel.view(0x23).tones[0].value == 80);

    panel.selectTarget(Target::Both);
    panel.move(0x2B, 64);
    const auto& pair = panel.prepareEdits(24);
    assert(pair.count == 2 && pair.messages[0][6] == 1 && pair.messages[1][6] == 2);
    assert(pair.messages[0][7] == 0x2B && pair.messages[1][8] == 64);
    panel.completeEdits(2);
    assert(!panel.startManual());

    panel.selectTarget(Target::A);
    panel.setPosition(0x22, 100);
    assert(panel.startManual());
    const auto expectedCutoff = panel.view(0x22).position;
    panel.selectTarget(Target::B);
    panel.setPosition(0x22, 22);
    bool addresses[128]{};
    for (unsigned index = 0; index < controlCount; ++index) {
        const auto& write = panel.prepareEdits(36 + 12 * index);
        assert(write.count == 1);
        const auto& message = write.messages[0];
        assert(message[3] == 2 && message[5] == 0x20 && message[6] == 1);
        assert(message[7] == controls[index].address && !addresses[message[7]]);
        addresses[message[7]] = true;
        if (message[7] == 0x22) assert(message[8] == expectedCutoff);
        panel.completeEdits(1);
        assert(panel.manualProgress() == index + 1);
    }
    assert(!panel.manualActive());
    assert(panel.view(0x22).tones[0].value == 100);
    assert(panel.view(0x22).tones[1].source == Source::Unknown);
    assert(panel.startManual());
    assert(panel.prepareEdits(1000).count == 1);
    panel.completeEdits(0);
    assert(!panel.manualActive() && panel.view(0x22).tones[0].source == Source::Unknown);

    const auto patch = panel.recallPatch(127);
    assert(patch.length == 2 && patch.bytes[0] == 0xC2 && patch.bytes[1] == 127);
    const Byte expectedLoad[] = {0xF0, 0x41, 0x36, 2, 0x24, 0x30, 1, 0x26, 50, 0xF7};
    const auto tone = panel.loadTone(2, 51);
    assert(tone.length == sizeof expectedLoad && std::memcmp(tone.bytes, expectedLoad, tone.length) == 0);

    PanelController cycle;
    const auto chorus = vecoven::edit(1, 1, 0x2B, 32);
    cycle.receive(chorus.bytes, chorus.length);
    assert(cycle.nextChoice(0x2B) == 64);
    cycle.move(0x2B, 64);
    assert(cycle.nextChoice(0x2B) == 0); // A second tap can arrive before the first write goes out.
    cycle.selectTarget(Target::Both);
    assert(cycle.nextChoice(0x2B) == 0); // With B unknown, use the panel position.
    assert(cycle.nextChoice(0x22) == -1);

    MomentaryButton button;
    button.press(100);
    assert(button.release(699) == ButtonAction::Tap);
    button.press(1000);
    assert(button.tick(1600) == ButtonAction::LongPress);
    assert(button.tick(1700) == ButtonAction::None && button.release(1800) == ButtonAction::None);
    button.press(2000);
    assert(button.release(2600) == ButtonAction::LongPress);
    button.press(3000);
    button.cancel();
    assert(button.release(3100) == ButtonAction::None);

    Indicator indicator;
    indicator.set(LedMode::SlowFlash, 65, 20);
    assert(indicator.level(519) == 65 && indicator.level(520) == 0);
    indicator.set(LedMode::SlowFlash, 22, 600);
    assert(indicator.level(600) == 0 && indicator.level(1020) == 22);
    indicator.set(LedMode::Flash, 40, 1040);
    assert(indicator.level(1289) == 40 && indicator.level(1290) == 0);
    indicator.set(LedMode::On, 110, 1300);
    assert(indicator.level(5000) == 100);
    indicator.set(LedMode::Off, 100, 5001);
    assert(indicator.level(5001) == 0);
}
