#pragma once

#include "encoder_input.hpp"
#include "extra_params.hpp"
#include "name_list.hpp"
#include "tone_write.hpp"
#include "vcf_panel.hpp"

namespace bench {

// Only the navigation target links this adapter. Keep the stored destination
// independent of the panel's local A/B/Both edit target.
class Navigation {
public:
    explicit Navigation(VcfPanel& panel) : panel_(panel) {}
    NavigationFrame scan(const VcfPanel::Readings& adc, unsigned buttons, bool push,
                          int steps, uint32_t now);
    void receive(uint8_t byte, uint32_t now);
    void receiveError();
    bool paint(uint32_t now, ssd1309::Frame& frame);
    enum class Page { Panel, Menu, Extras, Edit, Names, WriteKind, Browse, Review, Result, Counter,
                      Setup, Display, Writing };
    Directory names;
    Page page() const { return page_; }
    int cursor() const { return cursor_; }
    int loaded(unsigned destination) const { return loaded_[destination]; }
    ToneWrite::State writeState() const { return write_.state(); }

private:
    enum Item { Extra, Patch, ToneA, ToneB, Write, Test, Names, Setup, Count };
    void turn(int steps);
    NavigationFrame select(uint32_t now);
    void back();
    void draw(ssd1309::Frame& frame) const;
    void drawMain(ssd1309::Frame& frame) const;
    void invalidateMain(int destination);
    void openList();
    mks70::MidiFrame loadSlot();
    int slots() const;
    void cancelStaging();
    void interruptWrite();
    void finishWrite();
    NavigationFrame serviceWrite(uint32_t now, bool click, bool goBack, int steps);
    void drawBrowse(ssd1309::Frame& frame) const;
    void drawWrite(ssd1309::Frame& frame) const;
    bool canWrite() const;
    ToneWrite write_;
    mks70::Byte pairedTones_ = 0;
    int recoveryChoice_ = 0;
    Parameter parameter() const { return extra::list[extraIndex_].parameter; }
    bool changed() const;
    VcfPanel& panel_;
    Page page_ = Page::Panel;
    Item item_ = Extra;
    int extraIndex_ = 0;
    Click push_, back_;
    bool ignorePush_ = false;
    bool dirty_ = true;
    uint32_t painted_ = 0;
    bool saving_ = false, error_ = false;
    int cursor_ = 0;
    int base_[2]{};
    int loaded_[3]{-1,-1,-1};
    int requested_[3]{-1,-1,-1};
    // Only confirmed PGR/APR pairs, independent of the browser and flash.
    struct Identity {
        int slot = -1;
        char name[19]{};
    };
    Identity current_[3]{};
    mks70::Indicator editFlash_{};
    uint8_t plainBadges_ = 0;
    uint32_t waitStart_ = 0, waitMs_ = 0;
    unsigned refreshed_ = 0;
    int destination_ = 0;
    bool confirm_ = false;
    uint32_t reviewed_ = 0;
    bool validEdit_ = false;
};

} // namespace bench
