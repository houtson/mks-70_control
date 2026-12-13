#include "cutoff.hpp"

#include <cassert>
#include <cstring>

using namespace mks70;

int main() {
    CutoffController cutoff;
    cutoff.resetLink(3);
    cutoff.move(20);
    assert(cutoff.view().position == 20);
    assert(cutoff.view().pickup == Pickup::Waiting);
    assert(cutoff.prepareEdits(0).count == 0);

    Byte apr[67]{0xF0, 0x41, 0x35, 2, 0x24, 0x20, 1};
    apr[7 + 0x22] = 60;
    apr[66] = 0xF7;
    assert(cutoff.receive(apr, sizeof apr));
    assert(cutoff.view().tones[0].source == Source::Rack);
    assert(cutoff.view().pickup == Pickup::Align);
    cutoff.move(90);
    assert(cutoff.view().pickup == Pickup::Live);
    assert(cutoff.prepareEdits(1).count == 0);
    cutoff.move(91);
    const auto& single = cutoff.prepareEdits(2);
    const Byte expected[] = {0xF0, 0x41, 0x36, 2, 0x24, 0x20, 1, 0x22, 61, 0xF7};
    assert(single.count == 1 && std::memcmp(single.messages[0], expected, sizeof expected) == 0);
    assert(cutoff.view().tones[0].value == 60);
    cutoff.completeEdits(1);
    assert(cutoff.view().tones[0].source == Source::Sent);

    cutoff.move(100);
    assert(cutoff.prepareEdits(13).count == 0);
    cutoff.selectTarget(Target::Both);
    assert(cutoff.view().pickup == Pickup::Waiting);
    assert(cutoff.prepareEdits(14).count == 0);

    Byte ipr[] = {0xF0, 0x41, 0x36, 2, 0x24, 0x20, 2, 0x22, 120, 0xF7};
    ipr[3] = 1;
    assert(!cutoff.receive(ipr, sizeof ipr));
    ipr[3] = 2;
    assert(cutoff.receive(ipr, sizeof ipr));
    assert(cutoff.view().pickup == Pickup::Relative);
    cutoff.move(105);
    cutoff.move(110);
    const auto& pair = cutoff.prepareEdits(14);
    assert(pair.count == 2);
    assert(pair.messages[0][6] == 1 && pair.messages[0][8] == 71);
    assert(pair.messages[1][6] == 2 && pair.messages[1][8] == 127);
    cutoff.completeEdits(2);

    cutoff.move(108);
    assert(cutoff.prepareEdits(26).count == 2);
    cutoff.completeEdits(1);
    assert(cutoff.view().pickup == Pickup::Waiting);

    cutoff.seed(Target::A);
    assert(cutoff.prepareEdits(38).count == 1);
    cutoff.completeEdits(1);
    assert(cutoff.view().tones[0].value == 108);

    cutoff.selectTarget(Target::A);
    assert(cutoff.view().pickup == Pickup::Align);
    cutoff.move(107);
    const Byte patchRecall[] = {0xF0, 0x41, 0x34, 2, 0x24, 0x30, 1, 0, 0, 0xF7};
    assert(cutoff.receive(patchRecall, sizeof patchRecall));
    assert(cutoff.view().pickup == Pickup::Waiting);
    assert(cutoff.prepareEdits(50).count == 0);
}
