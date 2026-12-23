#pragma once

#include "factory_names.hpp"
#include "vecoven.hpp"
#include <cstring>

namespace bench {
// Stored in the first formerly reserved byte. Existing records contain zero.
enum class MainDisplay : uint8_t { Name = 0, Slot = 1, Echo = 2 };

struct NameList {
    using Byte = mks70::Byte;
    enum Origin : Byte { Unknown, Dump, Recall };
    char patches[128][19]{};
    char tones[100][11]{};
    Origin patchSource[128]{}, toneSource[100]{};

    const char* name(bool tone, unsigned slot) const {
        if (!tone) return patches[slot];
        if (toneSource[slot] != Unknown) return tones[slot];
        return slot < 50 ? "" : factoryNames[slot - 50];
    }

    // Count known slots including intentional blanks. Exclude cartridge
    // Patches and preset Tones from the internal bank totals.
    int internalCount(bool tone) const {
        const auto* sources = tone ? toneSource : patchSource;
        int known = 0;
        for (int i = 0; i < (tone ? 50 : 64); ++i)
            if (sources[i] != Unknown) ++known;
        return known;
    }

    bool learn(bool tone, unsigned slot, const char* value, Origin origin) {
        if (slot >= (tone ? 100u : 128u)) return false;
        auto& source = tone ? toneSource[slot] : patchSource[slot];
        char* dst = tone ? tones[slot] : patches[slot];
        if (source == origin && std::strcmp(value, dst) == 0) return false;
        source = origin;
        const unsigned size = tone ? sizeof tones[0] : sizeof patches[0];
        std::memset(dst, 0, size);
        std::strncpy(dst, value, size - 1);
        return true;
    }
};

// Only a matched number + snapshot identifies a slot. Editing a name is
// not proof it was saved. Never persist the current sound or pickup state.
class Directory {
public:
    NameList list{};
    MainDisplay display = MainDisplay::Name;
    void setDisplay(MainDisplay choice) {
        if (display == choice) return;
        display = choice;
        ++revision;
    }
    uint32_t revision = 0;
    bool saving = false, error = false;
    void cancel() { pending_ = -1; }
    void clear() {
        cancel();
        std::memset(list.patches, 0, sizeof list.patches);
        std::memset(list.tones, 0, sizeof list.tones);
        for (auto& source : list.patchSource) source = NameList::Unknown;
        for (auto& source : list.toneSource) source = NameList::Unknown;
        ++revision;
    }
    // Return the matched live slot even when the saved name hasn't changed.
    // Dump records never identify the current sound.
    int receive(const mks70::Feedback& f, uint32_t now) {
        using Kind = mks70::FeedbackKind;
        const int pending = pending_;
        cancel();
        if (f.kind == Kind::Recall) {
            pending_ = f.tone;
            slot_ = f.number;
            started_ = now;
        } else if (f.kind == Kind::StoredPatch || f.kind == Kind::StoredTone) {
            revision += list.learn(f.kind == Kind::StoredTone, f.number, f.name, NameList::Dump);
        } else if (pending == f.tone && now - started_ <= 500 && (!pending || slot_ < 100) &&
                   (f.kind == Kind::Patch || f.kind == Kind::Snapshot)) {
            revision += list.learn(pending != 0, slot_, f.name, NameList::Recall);
            return slot_;
        }
        return -1;
    }
private:
    int pending_ = -1;
    unsigned slot_ = 0;
    uint32_t started_ = 0;
};
} // namespace bench
