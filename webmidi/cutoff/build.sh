#!/bin/sh
set -eu

cd "$(dirname "$0")/../.."
compiler=${1:-clang++}

"$compiler" --target=wasm32-unknown-unknown -std=c++17 -Os -Wall -Wextra -Werror \
    -ffreestanding -fno-exceptions -fno-rtti -nostdlib -Wl,--no-entry \
    -Wl,--export-memory \
    -Wl,--export=reset_link,--export=select_target,--export=move_cutoff,--export=seed_cutoff \
    -Wl,--export=midi_input,--export=receive_midi \
    -Wl,--export=prepare_edits,--export=edit_bytes,--export=complete_edits \
    -Wl,--export=pickup_state,--export=cutoff_position,--export=tone_value,--export=tone_source \
    src/controller.cpp src/vecoven.cpp src/main.cpp -o webmidi/cutoff/engine.wasm
