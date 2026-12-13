#include "controller.hpp"
#include "panel_io.hpp"

namespace {
mks70::PanelController controller;
mks70::MomentaryButton manualButton;
mks70::Indicator activity;
mks70::Byte input[128];
const mks70::EditBatch* edits;
mks70::MidiFrame command;
mks70::Feedback feedback;
}

extern "C" {
void reset_link(unsigned channel) { controller.resetLink(channel); }
void select_target(unsigned target) { controller.selectTarget(static_cast<mks70::Target>(target)); }
void direct_mode(bool direct) { controller.setDirect(direct); }
void initialise_position(unsigned address, unsigned value) { controller.setPosition(address, value); }
void move_control(unsigned address, unsigned value) { controller.move(address, value); }
bool nudge_control(unsigned address, int delta) { return controller.nudge(address, delta); }
void invalidate_tone(unsigned tone) { controller.invalidate(static_cast<mks70::Target>(tone)); }

bool start_manual() { return controller.startManual(); }
void stop_pending() { controller.stop(); }
bool manual_active() { return controller.manualActive(); }
bool has_pending() { return controller.hasPending(); }
unsigned manual_progress() { return controller.manualProgress(); }
void manual_press(uint32_t now) { manualButton.press(now); }
void manual_cancel() { manualButton.cancel(); }
unsigned manual_release(uint32_t now) { return static_cast<unsigned>(manualButton.release(now)); }
unsigned manual_tick(uint32_t now) { return static_cast<unsigned>(manualButton.tick(now)); }

mks70::Byte* midi_input() { return input; }
unsigned receive_midi(unsigned length) {
    if (length > sizeof(input)) return 0;
    feedback = controller.receive(input, length);
    return static_cast<unsigned>(feedback.kind);
}
unsigned feedback_tone() { return feedback.tone; }
unsigned feedback_number() { return feedback.number; }
const char* feedback_name() { return feedback.name; }

unsigned prepare_edits(uint32_t now) {
    edits = &controller.prepareEdits(now);
    return edits->count;
}
const mks70::Byte* edit_bytes() { return edits->messages[0]; }
void complete_edits(unsigned sent) { controller.completeEdits(sent); }

unsigned prepare_patch(unsigned program) {
    command = controller.recallPatch(program);
    return command.length;
}
unsigned prepare_tone(unsigned tone, unsigned number) {
    command = controller.loadTone(tone, number);
    return command.length;
}
const mks70::Byte* command_bytes() { return command.bytes; }

unsigned pickup_state(unsigned address) { return static_cast<unsigned>(controller.view(address).pickup); }
unsigned panel_position(unsigned address) { return controller.view(address).position; }
int next_choice(unsigned address) { return controller.nextChoice(address); }
unsigned tone_value(unsigned address, unsigned tone) { return controller.view(address).tones[tone].value; }
unsigned tone_source(unsigned address, unsigned tone) { return static_cast<unsigned>(controller.view(address).tones[tone].source); }
unsigned indicator_level(unsigned mode, unsigned brightness, uint32_t now) {
    activity.set(static_cast<mks70::LedMode>(mode), brightness, now);
    return activity.level(now);
}
}
