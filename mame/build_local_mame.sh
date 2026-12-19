#!/bin/bash
# Build the MAME 0.289 driver subset with MKS-70 external SCI and MIDI ports.
# macOS/Apple Silicon, Xcode Command Line Tools and Homebrew SDL2 required.
# Does not install or replace the user's system MAME.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
build_dir="${MKS70_MAME_BUILD_DIR:-$here/.build}"
jobs="${JOBS:-8}"
sdl_root="${SDL2_ROOT:-/opt/homebrew/opt/sdl2}"
version=mame0289
sha=0929cc749afabcef892900e10dd90bd8b05f94a7dde8f367ac6a5d2082589f84

if [[ ! -x "$sdl_root/bin/sdl2-config" ]]; then
    echo "SDL2 not found. Install Homebrew sdl2 or set SDL2_ROOT." >&2
    exit 1
fi
mkdir -p "$build_dir"
build_dir="$(cd "$build_dir" && pwd)"
archive="$build_dir/$version.tar.gz"
source="$build_dir/mame-$version"
if [[ ! -d "$source" ]]; then
    if [[ ! -f "$archive" ]]; then
        curl --fail --location --retry 2 \
            "https://github.com/mamedev/mame/archive/refs/tags/$version.tar.gz" \
            -o "$archive.part"
        mv "$archive.part" "$archive"
    fi
    printf '%s  %s\n' "$sha" "$archive" | shasum -a 256 -c -
    tar -xzf "$archive" -C "$build_dir"
fi
cd "$source"
apply_local_patch() {
    local patchfile="$1"
    if patch -p1 --forward --dry-run < "$patchfile" >/dev/null 2>&1; then
        patch -p1 --forward < "$patchfile"
    elif patch -p1 --reverse --dry-run < "$patchfile" >/dev/null 2>&1; then
        echo "$(basename "$patchfile") already applied."
    else
        echo "Source does not match $(basename "$patchfile"); refusing to modify it." >&2
        exit 1
    fi
}
# The MIDI patch changes context in the clock patch. Check the newer
# patch first so a second build does not try to reapply the older one.
if patch -p1 --reverse --dry-run < "$here/midi-ports-0289.patch" >/dev/null 2>&1; then
    driver=src/mame/roland/roland_jx8p.cpp
    if ! grep -Fq 'CLOCK(config, "midiclock", 31'\''250 * 8)' "$driver" ||
       ! grep -Fq 'm_assignercpu->clock_serial();' "$driver"; then
        echo "MIDI ports exist but the expected SCI clock is missing." >&2
        exit 1
    fi
    echo "SCI clock and MIDI port patches already applied."
else
    apply_local_patch "$here/external-sci-clock-0289.patch"
    apply_local_patch "$here/midi-ports-0289.patch"
fi
apply_local_patch "$here/portmidi-status-resync-0289.patch"
make -j"$jobs" SUBTARGET=mks70 SOURCES=src/mame/roland/roland_jx8p.cpp \
    REGENIE=1 OSD=sdl USE_LIBSDL=1 SDL_INSTALL_ROOT="$sdl_root" OPTIMIZE=1 NOWERROR=1
mkdir -p "$here/local"
cp mks70 "$here/local/mame-mks70.new"
mv "$here/local/mame-mks70.new" "$here/local/mame-mks70"
echo "Built $here/local/mame-mks70"
