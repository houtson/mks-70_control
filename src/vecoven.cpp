#include "vecoven.hpp"

namespace mks70::vecoven {

MidiFrame edit(Byte channel, Byte tone, Byte address, Byte value) {
    return {{0xF0, 0x41, 0x36, static_cast<Byte>(channel - 1), 0x24, 0x20,
             tone, address, value, 0xF7}, 10};
}

MidiFrame recall(Byte channel, Byte program) {
    if (program > 127) return {};
    return {{static_cast<Byte>(0xC0 | (channel - 1)), program}, 2};
}

MidiFrame loadTone(Byte channel, Byte tone, Byte number) {
    if (number < 1 || number > 100 || (tone != 1 && tone != 2)) return {};
    const Byte address = tone == 1 ? 0x1D : 0x26;
    return {{0xF0, 0x41, 0x36, static_cast<Byte>(channel - 1), 0x24, 0x30, 1,
             address, static_cast<Byte>(number - 1), 0xF7}, 10};
}

namespace {
void readName(char* result, const Byte* payload, unsigned count, bool packed) {
    unsigned size = 0;
    for (unsigned index = 0; index < count; ++index) {
        Byte character = payload[index];
        if (packed) {
            character = ((payload[2 * index] << 4) | payload[2 * index + 1]) & 0x7F;
            if (character < 10) character += '0';
        }
        if (character < 32 || character == 127) character = ' ';
        if (size || character != ' ') result[size++] = character;
    }
    while (size && result[size - 1] == ' ') --size;
    result[size] = 0;
}
}

Feedback decode(const Byte* message, unsigned length, Byte channel) {
    if (length < 8 || message[0] != 0xF0 || message[length - 1] != 0xF7 ||
        message[1] != 0x41 || message[3] != channel - 1 || message[4] != 0x24) return {};
    for (unsigned index = 1; index < length - 1; ++index) {
        if (message[index] > 127) return {};
    }

    const Byte operation = message[2];
    const Byte group = message[6];
    const bool tone = message[5] == 0x20 && (group == 1 || group == 2);
    const bool patch = message[5] == 0x30 && group == 1;
    const Byte* payload = message + 7;

    if (operation == 0x34 && (patch || tone) && length == 10 && payload[1] == 0) {
        return {FeedbackKind::Recall, static_cast<Byte>(tone ? group : 0), payload[0]};
    }
    if (operation == 0x34 && patch && length == 11 && payload[0] == 0 && payload[2] == 0) {
        return {FeedbackKind::Recall, 0, payload[1]};
    }
    if (operation == 0x35 && patch && length >= 59) {
        Feedback feedback{FeedbackKind::Patch};
        readName(feedback.name, payload, 18, false);
        return feedback;
    }
    if (operation == 0x35 && tone && length == 67) {
        Feedback feedback{FeedbackKind::Snapshot, group};
        readName(feedback.name, payload, 10, false);
        return feedback;
    }
    if (operation == 0x36 && tone && length >= 10 && length % 2 == 0) {
        return {FeedbackKind::Edit, group};
    }
    // Internal bank only. Cartridge user Tones are not slots 051–100.
    if (operation == 0x37 && tone && group == 1 && length == 69 &&
        payload[0] == 0 && payload[1] < 50) {
        Feedback feedback{FeedbackKind::StoredTone, 0, payload[1]};
        readName(feedback.name, payload + 2, 10, false);
        return feedback;
    }
    if (operation == 0x37 && message[5] == 0x30 && (group == 1 || group == 2) &&
        length == 106 && payload[0] == 0 && payload[1] < 64) {
        for (unsigned index = 2; index < 98; ++index) {
            if (payload[index] > 15) return {};
        }
        Feedback feedback{FeedbackKind::StoredPatch, 0, static_cast<Byte>(payload[1] + (group - 1) * 64)};
        readName(feedback.name, payload + 2, 18, true);
        return feedback;
    }
    return {};
}

}
