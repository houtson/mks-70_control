// Host-only reproduction for the Candidate 1 review. No MIDI device is opened.
#include "controller.hpp"
#include <cassert>
#include <cstdio>

using namespace mks70;

int main() {
    constexpr Byte cutoff = 0x22;
    PanelController panel;
    panel.resetLink(3);
    for (Byte part = 1; part <= 2; ++part) {
        const Byte edit[] = {0xf0, 0x41, 0x36, 2, 0x24, 0x20, part, cutoff,
                             Byte(part == 1 ? 40 : 110), 0xf7};
        const auto result = panel.receive(edit, sizeof edit);
        assert(result.kind == FeedbackKind::Edit);
    }
    panel.setPosition(cutoff, 50);
    panel.selectTarget(Target::Both);
    auto check = [&](int a, int b) {
        const auto view = panel.view(cutoff);
        std::printf("Position %d   A %d   B %d\n", view.position,
                    view.tones[0].value, view.tones[1].value);
        assert(view.tones[0].value == a && view.tones[1].value == b);
    };
    auto move = [&](Byte position, unsigned time) {
        panel.move(cutoff, position);
        const auto& edits = panel.prepareEdits(time);
        panel.completeEdits(edits.count);
    };
    check(40, 110);
    move(60, 12);
    check(50, 120);
    move(80, 24);
    check(70, 127);
    move(50, 36);
    check(40, 97);
}
