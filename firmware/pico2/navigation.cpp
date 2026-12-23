#include "navigation.hpp"
#include "extra_display.hpp"
#include "menu_display.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace bench {
using namespace mks70;

namespace {
constexpr const char* items[]{"EXTRA PARAMS", "PATCH", "TONE A", "TONE B", "WRITE", "ENCODER TEST", "NAME CACHE", "SETUP"};
using WriteState = ToneWrite::State;
constexpr const char* displays[]{"NAME FIRST", "SLOT FIRST", "DISPLAY ECHO"};
Target affected(int dest) { return dest ? static_cast<Target>(dest) : Target::Both; }
bool selected(Target target, int index) { return (int(target) & (1 << index)) != 0; }
}

void Navigation::cancelStaging() {
    if (push_.held()) ignorePush_ = true;
    if (page_ == Page::Review) page_ = Page::Browse;
    if (page_ == Page::Edit) page_ = Page::Extras;
    confirm_ = false;
    if (page_ != Page::Panel) dirty_ = true;
}

void Navigation::invalidateMain(int dest) {
    pairedTones_ &= ~unsigned(affected(dest));
    current_[dest] = {};
    if (!dest) current_[1] = current_[2] = {};
    dirty_ = true;
}

void Navigation::receiveError() {
    if (write_.active()) interruptWrite();
    panel_.receiveError();
    names.cancel();
    invalidateMain(0);
    waitMs_ = 0;
    cancelStaging();
    for (int i = 0; i < 3; ++i) loaded_[i] = requested_[i] = -1;
    refreshed_ = 0;
}

void Navigation::receive(uint8_t byte, uint32_t now) {
    const bool partial = panel_.receiving();
    const unsigned length = panel_.parse(byte);
    if (!length) {
        if (partial && byte < 0xf8 && (!panel_.receiving() || byte == 0xf0)) {
            receiveError();
            if (byte == 0xf0) panel_.parse(byte);
        }
        return;
    }
    const auto* data = panel_.message();
    // Verification is complete. A subsequent distinct native event ends
    // the short confirmation display and belongs to the normal receiver.
    if (write_.state() == WriteState::Verified && data[1] != 0x7d) finishWrite();
    if (write_.active() && data[1] != 0x7d) {
        // Keep provisional number/data pairs away from normal pickup, badges
        // and name learning. Only a full, matching readback is committed.
        write_.receive(data, length, now);
        if (write_.state() == WriteState::Unverified) {
            interruptWrite();
            const auto unexpected = vecoven::decode(data, length, VcfPanel::channel);
            if (unexpected.kind == FeedbackKind::Recall && unexpected.tone != write_.part()) {
                if (!unexpected.tone) panel_.resetPatchTarget();
                receiveError();
            }
        } else if (write_.state() == WriteState::Verified) {
            const auto f = vecoven::decode(data, length, VcfPanel::channel);
            const int slot = write_.destination();
            panel_.applyWriteResult(f.tone, write_.working(), Source::Rack);
            pairedTones_ |= f.tone;
            loaded_[f.tone] = current_[f.tone].slot = slot;
            std::memcpy(current_[f.tone].name, f.name, sizeof f.name);
            names.revision += names.list.learn(true, slot, f.name, NameList::Recall);
            reviewed_ = now;
        }
        dirty_ = true;
        return;
    }
    const auto f = panel_.receiveFrame(data, length, now);
    if (length >= 5 && data[1] == 0x41 && data[3] == VcfPanel::channel - 1 &&
        f.kind == FeedbackKind::Ignored) {
        // Unsupported or damaged Roland data cannot establish a write source.
        names.cancel();
        pairedTones_ = 0;
        cancelStaging();
    }
    if (f.kind == FeedbackKind::Ignored) return;
    const int paired = names.receive(f, now);
    if (f.kind == FeedbackKind::StoredPatch || f.kind == FeedbackKind::StoredTone) {
        if (item_ == Write) cancelStaging();
        if (page_ != Page::Panel) dirty_ = true;
        return;
    }
    // Never apply a staged change to a different sound or a stale value.
    cancelStaging();
    if (f.kind == FeedbackKind::Recall) {
        invalidateMain(f.tone);
        // Coalesce the six replies. If a pair never arrives, show the
        // confirmed fields with dashes for the gaps after a short pause.
        waitStart_ = now;
        waitMs_ = 100;
        if (!f.tone) {
            loaded_[1] = loaded_[2] = requested_[1] = requested_[2] = -1;
        }
        refreshed_ &= ~unsigned(affected(f.tone));
        requested_[f.tone] = -1;
        loaded_[f.tone] = f.tone && f.number >= 100 ? -1 : f.number;
    } else if (f.kind == FeedbackKind::Snapshot) {
        refreshed_ |= f.tone;
        if (paired < 0) pairedTones_ &= ~f.tone;
        else pairedTones_ |= f.tone;
    }
    if (paired >= 0) {
        auto& part = current_[f.tone];
        part.slot = paired;
        std::memcpy(part.name, f.name, sizeof part.name);
        if (current_[0].slot >= 0 && current_[1].slot >= 0 && current_[2].slot >= 0)
            waitMs_ = 0;
        dirty_ = true;
    }
}

int Navigation::slots() const {
    if (item_ == Write) return 50;
    return destination_ ? 100 : 128;
}

void Navigation::openList() {
    const int last = requested_[destination_] >= 0 ? requested_[destination_] : loaded_[destination_];
    cursor_ = last < 0 || last >= slots() ? 0 : last;
    page_ = Page::Browse;
}

void Navigation::turn(int steps) {
    switch (page_) {
    case Page::Menu:
        item_ = static_cast<Item>(std::clamp(int(item_) + steps, 0, int(Count) - 1));
        break;
    case Page::Extras:
        extraIndex_ = std::clamp(extraIndex_ + steps, 0, extra::count - 1);
        break;
    case Page::Names: confirm_ = steps > 0; break;
    case Page::Display: cursor_ = std::clamp(cursor_ + steps, 0, int(std::size(displays)) - 1); break;
    case Page::Edit:
        if (validEdit_) {
            const int primary = panel_.target() == Target::B ? 1 : 0;
            if (const int n = parameter().definition()->choices) cursor_ = std::clamp(cursor_ + steps, 0, n - 1);
            else {
                const int largest = panel_.target() == Target::Both ? std::max(base_[0], base_[1]) : base_[primary];
                const int smallest = panel_.target() == Target::Both ? std::min(base_[0], base_[1]) : base_[primary];
                cursor_ = std::clamp(cursor_ + steps, -largest, 127 - smallest);
            }
        }
        break;
    case Page::WriteKind: destination_ = std::clamp(destination_ + steps, 1, 2); break;
    case Page::Browse: cursor_ = std::clamp(cursor_ + steps, 0, slots() - 1); break;
    case Page::Review: confirm_ = steps > 0; break;
    case Page::Counter: cursor_ = std::clamp(cursor_ + steps, -9999, 9999); break;
    default: break;
    }
}

void Navigation::back() {
    switch (page_) {
    case Page::Menu: page_ = Page::Panel; panel_.resumeMain(); break;
    case Page::Display: page_ = Page::Setup; break;
    case Page::Edit: page_ = Page::Extras; break;
    case Page::Review: case Page::Result: page_ = Page::Browse; break;
    case Page::Browse: page_ = item_ == Write ? Page::WriteKind : Page::Menu; break;
    default: page_ = Page::Menu; break;
    }
}

bool Navigation::changed() const {
    return validEdit_ && cursor_ != (parameter().definition()->choices ?
        base_[panel_.target() == Target::B] : 0);
}

NavigationFrame Navigation::select(uint32_t now) {
    switch (page_) {
    case Page::Panel:
        if (!panel_.pending()) { item_ = Extra; page_ = Page::Menu; }
        break;
    case Page::Menu:
        if (item_ == Setup) {
            page_ = Page::Setup;
        } else if (item_ == Names) {
            reviewed_ = now;
            confirm_ = false;
            page_ = Page::Names;
        } else if (item_ == Test) {
            cursor_ = 0;
            page_ = Page::Counter;
        } else if (item_ == Write) {
            destination_ = panel_.target() == Target::B ? 2 : 1;
            page_ = Page::WriteKind;
        } else if (item_ >= Patch) {
            destination_ = item_ - Patch;
            openList();
        } else page_ = Page::Extras;
        break;
    case Page::Setup:
        cursor_ = int(names.display);
        page_ = Page::Display;
        break;
    case Page::Display:
        names.setDisplay(static_cast<MainDisplay>(cursor_));
        panel_.resumeMain();
        page_ = Page::Panel;
        break;
    case Page::Names:
        if (confirm_) names.clear();
        confirm_ = false;
        page_ = Page::Menu;
        break;
    case Page::Extras: {
        const auto p = parameter();
        const auto v = panel_.view(p.address);
        const auto& def = *p.definition();
        validEdit_ = true;
        for (int i = 0; i < 2; ++i) {
            if (selected(panel_.target(), i) && v.tones[i].source == Source::Unknown)
                validEdit_ = false;
            base_[i] = def.choices ? def.choiceIndex(v.tones[i].value) : v.tones[i].value;
        }
        cursor_ = def.choices ? base_[panel_.target() == Target::B] : 0;
        page_ = Page::Edit;
        break;
    }
    case Page::Edit: {
        if (!changed()) { page_ = Page::Extras; break; }
        const auto p = parameter();
        const auto& def = *p.definition();
        panel_.applyEncoder(p, def.choices ? cursor_ * def.stride : cursor_, now);
        page_ = Page::Panel;
        break;
    }
    case Page::WriteKind:
        if (canWrite()) openList();
        break;
    case Page::Writing: break;
    case Page::Browse:
        if (item_ != Patch) {
            confirm_ = false;
            reviewed_ = now;
            page_ = Page::Review;
            break;
        }
        // The displayed Patch row is the destination. A single clean press
        // loads it and returns to the panel without an intermediate screen.
        if (panel_.pending()) break;
        page_ = Page::Panel;
        if (names.display == MainDisplay::Echo) panel_.beginPatchLoad(cursor_, now);
        else {
            panel_.resumeMain();
            waitStart_ = now;
            waitMs_ = 400;
        }
        return loadSlot();
    case Page::Review:
        if (!confirm_ || panel_.pending()) { page_ = Page::Browse; break; }
        if (item_ == Write) {
            confirm_ = false;
            if (!canWrite()) { page_ = Page::WriteKind; break; }
            const auto frame = write_.begin(VcfPanel::channel, destination_, current_[destination_].slot,
                                            cursor_, panel_.fullTone(destination_), now);
            if (!frame.length) { page_ = Page::WriteKind; break; }
            names.cancel();
            recoveryChoice_ = 0;
            page_ = Page::Writing;
            return frame;
        }
        page_ = Page::Result;
        return loadSlot();
    case Page::Result: page_ = Page::Browse; break;
    case Page::Counter: cursor_ = 0; break;
    }
    return {};
}

bool Navigation::canWrite() const {
    return (destination_ == 1 || destination_ == 2) &&
           current_[destination_].slot >= 0 && current_[destination_].slot < 100 &&
           (pairedTones_ & destination_) && panel_.fullTone(destination_) &&
           !panel_.pending() && !panel_.receiving();
}

void Navigation::interruptWrite() {
    write_.interrupt();
    recoveryChoice_ = 0;
    const Byte part = write_.part();
    panel_.invalidate(affected(part));
    invalidateMain(part);
    loaded_[part] = requested_[part] = -1;
    cancelStaging();
}

void Navigation::finishWrite() {
    write_.finish();
    page_ = Page::Panel;
    panel_.resumeMain();
    dirty_ = true;
    if (push_.held()) ignorePush_ = true;
}

NavigationFrame Navigation::serviceWrite(uint32_t now, bool click, bool goBack, int steps) {
    const auto state = write_.state();
    if (state == WriteState::Verified) {
        if (now - reviewed_ >= 1600) finishWrite();
        return {};
    }
    if (state == WriteState::Replayed) {
        if (click && !dirty_) finishWrite();
        return {};
    }
    if (state == WriteState::Unverified) {
        // No default action. BACK disarms a choice without dropping the copy.
        if (goBack || steps) {
            recoveryChoice_ = goBack ? 0 : (steps > 0 ? 1 : -1);
            dirty_ = true;
        } else if (click && !dirty_) {
            if (recoveryChoice_ < 0) finishWrite();
            else if (recoveryChoice_ > 0 && !panel_.receiving()) {
                recoveryChoice_ = 0;
                dirty_ = true;
                return write_.restore(now);
            }
        }
        return {};
    }
    const auto frame = write_.poll(now, panel_.receiving());
    if (write_.state() != state) dirty_ = true;
    if (write_.state() == WriteState::Unverified) {
        panel_.discardPartial();
        interruptWrite();
    }
    if (write_.state() == WriteState::Replayed) {
        const Byte part = write_.part();
        panel_.applyWriteResult(part, write_.working(), Source::Sent);
        pairedTones_ |= part;
        loaded_[part] = current_[part].slot = write_.source();
        const auto f = vecoven::decode(frame.bytes, frame.length, VcfPanel::channel);
        std::memcpy(current_[part].name, f.name, sizeof f.name);
        if (push_.held()) ignorePush_ = true;
    }
    return frame;
}

MidiFrame Navigation::loadSlot() {
    const auto frame = destination_ ? vecoven::loadTone(VcfPanel::channel, destination_, cursor_ + 1)
                                    : vecoven::recall(VcfPanel::channel, cursor_);
    const auto mask = affected(destination_);
    names.cancel();
    invalidateMain(destination_);
    panel_.invalidate(mask);
    refreshed_ &= ~unsigned(mask);
    if (!destination_) {
        panel_.resetPatchTarget();
        loaded_[1] = loaded_[2] = requested_[1] = requested_[2] = -1;
    }
    loaded_[destination_] = -1;
    requested_[destination_] = cursor_;
    return frame;
}

NavigationFrame Navigation::scan(const VcfPanel::Readings& adc, unsigned buttons, bool push,
                           int steps, uint32_t now) {
    const bool wasHeld = push_.held();
    const bool released = push_.update(push, now);
    const bool goBack = back_.update(buttons & 2, now);
    // A press combined with rotation or BACK must never become a load.
    if ((wasHeld || push_.held()) && (steps || buttons || goBack)) ignorePush_ = true;
    const bool click = released && !ignorePush_;
    if (!push_.held()) ignorePush_ = false;
    if (page_ == Page::Panel) {
        if (steps && !buttons && !wasHeld && !push_.held() && !back_.held() && !goBack)
            panel_.selectThirdPot(steps, adc[2], now);
        panel_.scan(adc, buttons, now);
        if (!buttons && click && !goBack) {
            dirty_ = true;
            return select(now);
        }
        return {};
    }

    // Keep reading absolute positions. Moving a pot while browsing must
    // neither edit a sound nor replay that movement on leaving the menu.
    panel_.scan(adc, 0, now, true);
    if (page_ == Page::Writing)
        return serviceWrite(now, click && !buttons && !back_.held(), goBack,
                            push_.held() || back_.held() || buttons ? 0 : steps);
    if ((page_ == Page::Review || page_ == Page::Names) && now - reviewed_ >= 10000) {
        if (page_ == Page::Names) page_ = Page::Menu;
        cancelStaging();
        return {};
    }
    if (page_ == Page::Counter && wasHeld != push_.held()) dirty_ = true;
    if (goBack) {
        back();
        dirty_ = true;
    } else if (!back_.held()) {
        if (click) {
            // Never commit a choice that hasn't reached the OLED yet.
            if (dirty_ && (page_ == Page::Review || page_ == Page::Edit || page_ == Page::Names || page_ == Page::Display ||
                           (page_ == Page::Browse && item_ == Patch) || item_ == Write)) return {};
            dirty_ = true;
            return select(now);
        }
        if (steps && !push_.held()) {
            turn(steps);
            dirty_ = true;
        }
    }
    return {};
}

namespace {
using ssd1309::Frame;

void slot(char (&out)[8], int dest, int index) {
    if (!dest) std::snprintf(out, sizeof out, "%c-%c%d", index < 64 ? 'I' : 'C',
                             'A' + index / 8 % 8, index % 8 + 1);
    else std::snprintf(out, sizeof out, "%03d", index + 1);
}

void spaced(Frame& frame, int x, int y, const char* label, int pitch) {
    for (; *label; ++label, x += pitch) {
        const char letter[]{*label, 0};
        graph::text(frame, x, y, letter);
    }
}

// The light 5 x 14 title uses at most 125 pixels (16 letters) or 124
// (18 letters). Both baselines leave room for drawGlyph's two OLED pages.
void title(Frame& frame, int y, const char* name) {
    const int length = std::strlen(name);
    const int pitch = length > 16 ? 7 : 8;
    const int width = (length - 1) * pitch + 5;
    int x = (ssd1309::width - width + 1) / 2;
    for (int i = 0; i < length; ++i, x += pitch)
        echo::drawGlyph(frame, (y / 8) * ssd1309::width + x, name[i], y % 8);
}
}

void Navigation::drawMain(Frame& frame) const {
    frame.fill(0);
    graph::badge(frame, panel_.target());
    graph::text(frame, 45, 2, "PATCH");
    const auto& patch = current_[0];
    char id[8] = "----";
    if (patch.slot >= 0) slot(id, 0, patch.slot);
    if (patch.slot < 0 && current_[1].slot < 0 && current_[2].slot < 0) {
        spaced(frame, 98, 2, id, 8);
        title(frame, 18, "NO PATCH DATA");
        graph::text(frame, 20, 47, "WAIT FOR RECALL");
        return;
    }
    const bool largeSlot = names.display == MainDisplay::Slot;
    if (largeSlot) graph::text(frame, 1, 17, id, false, 3);
    else spaced(frame, 98, 2, id, 8);
    title(frame, largeSlot ? 49 : 16, patch.slot < 0 ? "--" : patch.name);
    for (int i = 0; i < 2; ++i) {
        const auto& tone = current_[1 + i];
        char number[8] = "---";
        if (tone.slot >= 0) slot(number, 1 + i, tone.slot);
        const int x = largeSlot ? 76 : 0, y = largeSlot ? 12 + 18 * i : 36 + 16 * i;
        const bool inverse = !(plainBadges_ & (1u << i));
        if (inverse) graph::box(frame, x, y, 9, 11);
        graph::text(frame, x + 2, y + 2, i ? "B" : "A", inverse);
        if (largeSlot) graph::readout(frame, 91, y - 1, number);
        else {
            spaced(frame, 15, y + 2, number, 7);
            spaced(frame, 43, y + 2, tone.slot < 0 ? "--" : tone.name, 8);
        }
    }
}

void Navigation::drawWrite(Frame& frame) const {
    char header[16], label[32];
    const char part = 'A' + write_.part() - 1;
    std::snprintf(header, sizeof header, "WRITE %c", part);
    std::snprintf(label, sizeof label, "INT %03d", write_.destination() + 1);
    menu::heading(frame, header, label);
    switch (write_.state()) {
    case WriteState::Verified:
        if (write_.source() != write_.destination())
            menu::message(frame, "VERIFIED", "LINK CHANGED", "SAVE PATCH TOO");
        else menu::message(frame, "VERIFIED");
        break;
    case WriteState::Replayed:
        menu::message(frame, "EDITS SENT", "SAVE NOT VERIFIED");
        menu::button(frame, 39, 50, "OK", true);
        break;
    case WriteState::Unverified:
        spaced(frame, 3, 20, "UNVERIFIED", 7);
        std::snprintf(label, sizeof label, "COPY OF %c%03d IN RAM", part, write_.source() + 1);
        graph::text(frame, 3, 30, label);
        graph::text(frame, 3, 40, recoveryChoice_ > 0 ? "RESTORE EDITS?" :
                    recoveryChoice_ < 0 ? "DISCARD COPY?" : "TURN TO CHOOSE");
        // Unlike an ordinary confirmation, neither action starts armed.
        menu::button(frame, 0, 62, "DISCARD", recoveryChoice_ < 0);
        menu::button(frame, 66, 62, "RESTORE", recoveryChoice_ > 0);
        break;
    case WriteState::Settling:
        menu::message(frame, "WRITE SENT", "WAIT FOR RECALL");
        break;
    case WriteState::VerifyNumber: case WriteState::VerifyData:
        std::snprintf(label, sizeof label, "READING TONE %c", part);
        menu::message(frame, "VERIFYING", label);
        break;
    default:
        menu::message(frame, "WRITE EXCEPTION", "RESTORING EDITS");
        break;
    }
}

void Navigation::drawBrowse(Frame& frame) const {
    char info[24], row[24];
    const bool patch = item_ == Patch;
    if (patch || item_ == Write) {
        std::snprintf(info, sizeof info, "%d/%d", cursor_+1, slots());
        if (patch) {
            menu::heading(frame, "PATCH", info);
            // One push recalls immediately. Keep all 18 characters visible.
            graph::text(frame, 3, 19, names.list.name(false, cursor_));
        } else menu::heading(frame, destination_ == 1 ? "WRITE A INT" : "WRITE B INT", info);
    } else {
        const int current = loaded_[destination_], sent = requested_[destination_];
        char status[8] = "---";
        if (current >= 0 || sent >= 0) slot(status, destination_, current >= 0 ? current : sent);
        std::snprintf(info, sizeof info, "%s %s", sent >= 0 ? "SENT" : "RACK", status);
        menu::heading(frame, items[Patch + destination_], info);
    }
    menu::list(frame, slots(), cursor_, [&](int i) {
        char id[8];
        slot(id, destination_, i);
        const char* name = item_ == Write && names.list.toneSource[i] == NameList::Unknown ?
                           "UNKNOWN" : names.list.name(!patch, i);
        const auto length = std::strlen(name);
        if (patch && length > 12)
            std::snprintf(row, sizeof row, "%s %.8s..%.2s", id, name, name + length - 2);
        else std::snprintf(row, sizeof row, "%s %.12s", id, name);
        return row;
    }, patch ? menu::Layout{3, 28} : menu::Layout{});
}

void Navigation::draw(Frame& frame) const {
    frame.fill(0);
    char buf[32]{};
    const auto target = panel_.target();
    const char* storage = names.error ? "SAVE FAILED" : names.saving ? "SAVE PENDING" : "SAVED LOCALLY";
    if (page_ == Page::Menu) {
        static_assert(std::size(items) == Count);
        std::snprintf(buf, sizeof buf, "%d/%d", item_ + 1, Count);
        graph::badge(frame, target);
        menu::heading(frame, "MENU", buf, true);
        menu::list(frame, Count, item_, [](int i) { return items[i]; });
    } else if (page_ == Page::Setup) {
        menu::heading(frame, "SETUP");
        menu::list(frame, 1, 0, [](int) { return "MAIN DISPLAY"; }, {3});
        graph::text(frame, 4, 37, displays[int(names.display)]);
        menu::footer(frame, storage);
    } else if (page_ == Page::Display) {
        menu::heading(frame, "MAIN DISPLAY");
        menu::list(frame, std::size(displays), cursor_, [](int i) { return displays[i]; },
                   {3}, int(names.display));
    } else if (page_ == Page::Extras) {
        std::snprintf(buf, sizeof buf, "%d/%d", extraIndex_ + 1, extra::count);
        graph::badge(frame, target);
        menu::heading(frame, "EXTRA", buf, true);
        menu::list(frame, extra::count, extraIndex_, [](int i) { return extra::list[i].title; });
    } else if (page_ == Page::Names) {
        menu::heading(frame, "NAME CACHE");
        std::snprintf(buf, sizeof buf, "P %02d/64   T %02d/50",
                      names.list.internalCount(false), names.list.internalCount(true));
        graph::text(frame, 3, 20, buf);
        graph::text(frame, 3, 31, storage);
        graph::text(frame, 3, 41, "CLEAR LEARNED NAMES?");
        menu::confirm(frame, "CLEAR", confirm_);
    } else if (page_ == Page::Counter) {
        menu::heading(frame, "ENCODER TEST");
        std::snprintf(buf, sizeof buf, "STEPS %+d", cursor_);
        menu::message(frame, buf, push_.held() ? "BUTTON DOWN" : "BUTTON UP", "PUSH ZERO   BACK");
    } else if (page_ == Page::Edit) {
        extra::draw(frame, extra::list[extraIndex_], target, base_, cursor_, validEdit_, changed());
    } else if (page_ == Page::WriteKind) {
        menu::heading(frame, "WRITE INTERNAL");
        menu::list(frame, 2, destination_-1, [](int i) { return items[Patch + 1 + i]; }, {2, 18, 49});
        menu::footer(frame, canWrite() ? "CHECK BANK FIRST" :
                     destination_ == 1 ? "RECALL TONE A FIRST" : "RECALL TONE B FIRST");
    } else if (page_ == Page::Writing) {
        drawWrite(frame);
    } else if (page_ == Page::Browse) {
        drawBrowse(frame);
    } else if (item_ == Write && page_ == Page::Review) {
        const auto& source = current_[destination_];
        menu::heading(frame, destination_ == 1 ? "WRITE + RELOAD A" : "WRITE + RELOAD B");
        std::snprintf(buf, sizeof buf, "FROM  %03d %.10s", source.slot + 1, source.name);
        graph::text(frame, 3, 20, buf);
        const bool known = names.list.toneSource[cursor_] != NameList::Unknown;
        std::snprintf(buf, sizeof buf, "TO  I-%03d %.10s", cursor_ + 1,
                      known ? names.list.name(true, cursor_) : "UNKNOWN");
        graph::text(frame, 3, 30, buf);
        graph::text(frame, 3, 41, "MAY AFFECT PATCHES");
        menu::confirm(frame, "OVERWRITE", confirm_, 53);
    } else {
        char id[8];
        slot(id, destination_, cursor_);
        if (page_ == Page::Review) {
            menu::heading(frame, destination_ == 1 ? "LOAD A" : "LOAD B", id);
            menu::tall(frame, 3, 21, names.list.name(true, cursor_), 8);
            graph::text(frame, 3, 40, destination_ == 1 ? "A EDITS WILL BE LOST" : "B EDITS WILL BE LOST");
            menu::confirm(frame, "LOAD", confirm_);
        } else {
            menu::heading(frame, items[Patch + destination_], id);
            const auto needed = unsigned(affected(destination_));
            menu::message(frame, loaded_[destination_] == cursor_ ? "RACK CONFIRMED" : "REQUEST SENT",
                          (refreshed_ & needed) == needed ? "TONE DATA IN" : "WAIT TONE DATA",
                          "BACK TO LIST");
        }
    }
}

bool Navigation::paint(uint32_t now, Frame& frame) {
    if (page_ == Page::Panel) {
        if (names.display == MainDisplay::Echo || panel_.editing(now)) {
            dirty_ = true; // Redraw the local page when the overlay expires.
            return panel_.paint(now, frame);
        }
        if (now - waitStart_ < waitMs_) return false;
        // Keep both letters readable. Redraw only at a visible phase change.
        Byte edited = panel_.editedTones();
        if (current_[1].slot < 0) edited &= ~1u;
        if (current_[2].slot < 0) edited &= ~2u;
        editFlash_.set(edited ? LedMode::SlowFlash : LedMode::Off, 100, now);
        const Byte plain = editFlash_.level(now) ? 0 : edited;
        if (!dirty_ && plain == plainBadges_) return false;
        plainBadges_ = plain;
        waitMs_ = 0;
        drawMain(frame);
        dirty_ = false;
        return true;
    }
    if (now - painted_ < 33) return false;
    const bool storagePage = page_ == Page::Names || page_ == Page::Setup;
    if (!dirty_ && (!storagePage || (saving_ == names.saving && error_ == names.error))) return false;
    draw(frame);
    saving_ = names.saving;
    error_ = names.error;
    painted_ = now;
    dirty_ = false;
    return true;
}
} // namespace bench
