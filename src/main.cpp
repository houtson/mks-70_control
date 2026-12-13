#include "cutoff.hpp"

// Browser binding. Pico firmware can call CutoffController directly.
namespace {
mks70::CutoffController controller;
mks70::Byte input[128];
const mks70::EditBatch* edits;
}

extern "C" {
void reset_link(unsigned channel) { controller.resetLink(channel); }
void select_target(unsigned target) { controller.selectTarget(static_cast<mks70::Target>(target)); }
void move_cutoff(unsigned position) { controller.move(position); }
void seed_cutoff(unsigned tone) { controller.seed(static_cast<mks70::Target>(tone)); }

mks70::Byte* midi_input() { return input; }
bool receive_midi(unsigned length) {
    return length <= sizeof(input) && controller.receive(input, length);
}

unsigned prepare_edits(uint32_t now) {
    edits = &controller.prepareEdits(now);
    return edits->count;
}
const mks70::Byte* edit_bytes() { return edits->messages[0]; }
void complete_edits(unsigned sent) { controller.completeEdits(sent); }

unsigned pickup_state() { return static_cast<unsigned>(controller.view().pickup); }
unsigned cutoff_position() { return controller.view().position; }
unsigned tone_value(unsigned tone) { return controller.view().tones[tone].value; }
unsigned tone_source(unsigned tone) { return static_cast<unsigned>(controller.view().tones[tone].source); }
}
