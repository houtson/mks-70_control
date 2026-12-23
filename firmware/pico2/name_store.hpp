#pragma once

#include "name_list.hpp"
#include <cstddef>

namespace bench {

// Each sector is an independent snapshot. Write the commit word and checksum
// last, leaving the current sector untouched through erase and programming.
class NameStore {
public:
    static constexpr unsigned sectors = 8, sectorSize = 4096, pageSize = 256;
    static constexpr uint32_t quietMs = 2000;
    template<class Flash>
    void restore(Directory& dir, Flash& flash) {
        for (unsigned i = 0; i < sectors; ++i) {
            const auto* data = flash.read(i);
            if (!ours(data)) continue;
            std::memcpy(&record_, data, sizeof record_);
            if (record_.commit != commit || record_.checksum != checksum()) continue;
            if (active_ >= 0 && int32_t(record_.generation - generation_) <= 0) continue;
            active_ = i;
            generation_ = record_.generation;
            dir.list = record_.list;
            dir.display = record_.display <= MainDisplay::Echo ? record_.display : MainDisplay::Name;
        }
    }

    // Called once per loop. Coalesce a bank dump or a sequence of recalls.
    // Program at most one page per scan so the UART can be drained between pages.
    template<class Flash>
    void service(Directory& dir, Flash& flash, uint32_t now, bool busy) {
        if (seen_ != dir.revision) {
            seen_ = dir.revision;
            dir.error = false;
            dir.saving = true;
            lastBusy_ = now;
        }
        if (!dir.saving || dir.error) return;
        if (busy) { lastBusy_ = now; return; }
        if (now - lastBusy_ < quietMs) return;
        if (next_ < 0) {
            for (unsigned n = 1; n <= sectors; ++n) {
                const int i = (active_ + int(n)) % int(sectors);
                if (i == active_) continue;
                const auto* data = flash.read(i);
                const bool blank = erased(data);
                if (!blank && !ours(data)) continue; // Never erase unrelated content.
                next_ = i;
                offset_ = 0;
                writing_ = seen_;
                record_.generation = generation_ + 1;
                record_.list = dir.list;
                record_.display = dir.display;
                record_.commit = commit;
                record_.checksum = checksum();
                if (!blank) {
                    flash.erase(next_);
                    if (!erased(flash.read(next_))) fail(dir);
                    return;
                }
                break;
            }
            if (next_ < 0) { fail(dir); return; }
        }
        const auto* bytes = reinterpret_cast<const uint8_t*>(&record_);
        flash.program(next_, offset_, bytes + offset_);
        if (std::memcmp(flash.read(next_) + offset_, bytes + offset_, pageSize)) {
            fail(dir);
            return;
        }
        offset_ += pageSize;
        if (offset_ == sectorSize) {
            active_ = next_;
            next_ = -1;
            generation_ = record_.generation;
            dir.saving = seen_ != writing_;
        }
    }

private:
    static constexpr uint32_t commit = 0x454e4421;
    struct Record {
        char magic[8] = {'M','K','S','N','A','M','E','1'};
        uint32_t generation{};
        NameList list{};
        MainDisplay display{};
        uint8_t reserved[sectorSize - 21 - sizeof(NameList)]{};
        uint32_t checksum{}, commit{};
    } record_;
    static_assert(sizeof(Record) == sectorSize);
    static bool erased(const uint8_t* p) {
        for (unsigned i = 0; i < sectorSize; ++i) if (p[i] != 0xff) return false;
        return true;
    }
    static bool ours(const uint8_t* p) { return !std::memcmp(p, "MKSNAME1", 8); }
    uint32_t checksum() const {
        uint32_t h = 2166136261u;
        const auto* p = reinterpret_cast<const uint8_t*>(&record_);
        for (size_t i = 0; i < offsetof(Record, checksum); ++i) h = (h ^ p[i]) * 16777619u;
        return h;
    }
    void fail(Directory& dir) {
        next_ = -1;
        dir.error = true;
        dir.saving = false;
    }
    int active_ = -1, next_ = -1;
    unsigned offset_ = 0;
    uint32_t generation_ = 0, lastBusy_ = 0, seen_ = 0, writing_ = 0;
};
} // namespace bench
