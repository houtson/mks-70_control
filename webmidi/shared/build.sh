#!/bin/sh
set -eu

cd "$(dirname "$0")/../.."
compiler=${1:-clang++}
node webmidi/shared/generate-controls.mjs

"$compiler" --target=wasm32-unknown-unknown -std=c++17 -Os -Wall -Wextra -Werror \
    -ffreestanding -fno-exceptions -fno-rtti -nostdlib -Wl,--no-entry -Wl,--export-memory \
    -Wl,--export=reset_link,--export=select_target,--export=direct_mode \
    -Wl,--export=initialise_position,--export=move_control,--export=nudge_control,--export=invalidate_tone \
    -Wl,--export=start_manual,--export=stop_pending,--export=manual_active,--export=manual_progress,--export=has_pending \
    -Wl,--export=manual_press,--export=manual_cancel,--export=manual_release,--export=manual_tick \
    -Wl,--export=midi_input,--export=receive_midi,--export=feedback_tone,--export=feedback_number,--export=feedback_name \
    -Wl,--export=prepare_edits,--export=edit_bytes,--export=complete_edits \
    -Wl,--export=prepare_patch,--export=prepare_tone,--export=command_bytes \
    -Wl,--export=pickup_state,--export=panel_position,--export=next_choice,--export=tone_value,--export=tone_source,--export=indicator_level \
    src/controller.cpp src/vecoven.cpp src/web_panel.cpp -o webmidi/shared/engine.wasm
