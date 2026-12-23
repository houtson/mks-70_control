#pragma once

// Presets 051–100, first ten bytes of each decoded 59-byte record in
// original_firmware/mks70_boot_midi_102.syx. See docs/18-patch-tone-names.md.
namespace bench {
inline constexpr char factoryNames[][11]{
    "PIANO 1", "E.GRAND 1", "PIANO 3", "CELLO SECT", "ARCO STRNG",
    "LO STRINGS", "HI STRINGS", "BEE-THREE", "ORGAN 1", "CALIOPE",
    "PIPE ORGAN", "DRYSTLDRUM", "MUSIC BOX", "WINDCHIMES", "E. BASS",
    "SYNTH BASS", "SOUNDTRACK", "HOLLOW PAD", "FLUTE 1", "FRETNOT 1",
    "BIG OL PAD", "STABBRASS2", "POLYSYNTH2", "GOWESTBRS2", "GOWESTBRS1",
    "POLY BRASS", "GAMELANET", "CELESTE 2", "AGOGO BELL", "SYNDULCIMR",
    "GUITARCLAV", "PERKEPIANO", "PIANO 4", "SYNC LEAD", "SEQ*1",
    "RECORDERS", "BRIGHT BOW", "STRINGS 1", "STRINGS 2", "CHOIR",
    "MAY.S WIND", "MARIMBA", "METALLET", "SYNTHBELL2", "XMAS BELLS",
    "VIBES", "CHURCHBELL", "RES BELL", "KALIMBA 2", "GOWESTVOX",
};
} // namespace bench
