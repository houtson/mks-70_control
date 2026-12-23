#pragma once

#include <stdint.h>

namespace mks70 {

using Byte = uint8_t;
enum class Target : Byte { A = 1, B = 2, Both = 3 };

enum class FeedbackKind : Byte { Ignored, Recall, Patch, Snapshot, Edit, StoredPatch, StoredTone };
struct Feedback {
    FeedbackKind kind{};
    Byte tone{};
    Byte number{};
    char name[19]{};
};

struct MidiFrame {
    Byte bytes[10]{};
    Byte length{};
};

struct ToneData {
    Byte bytes[59]{};
};

namespace vecoven {
MidiFrame edit(Byte channel, Byte tone, Byte address, Byte value);
MidiFrame recall(Byte channel, Byte program);
MidiFrame loadTone(Byte channel, Byte tone, Byte number);
Feedback decode(const Byte* message, unsigned length, Byte channel);
}

}
