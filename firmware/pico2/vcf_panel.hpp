#pragma once

#include "panel_map.hpp"
#include "panel_io.hpp"
#include "display_echo.hpp"
#include "responsive_pot.hpp"

#include <array>

namespace bench {

// All state except the UART byte FIFO belongs to the foreground loop.
class VcfPanel {
public:
    static constexpr mks70::Byte channel = 3;
    using Readings = std::array<uint16_t, 3>;
    static constexpr uint32_t overlayMs = 1800;

    VcfPanel(); // Original A/B chord breadboard
    explicit VcfPanel(PanelMap map);
    mks70::Feedback receive(uint8_t byte, uint32_t now);
    unsigned parse(uint8_t byte);
    bool receiving() const { return stream_.partial(); }
    void discardPartial() { stream_.reset(); }
    const uint8_t* message() const { return stream_.data(); }
    mks70::Feedback receiveFrame(const uint8_t* bytes, unsigned length, uint32_t now);
    const mks70::ToneData* fullTone(uint8_t part) const { return controller_.fullTone(part); }
    void applyWriteResult(uint8_t part, const mks70::ToneData& tone, mks70::Source source) {
        controller_.applyWriteResult(part, tone, source);
    }
    void receiveError();
    // Buttons are active-high here after the GPIO inversion. Bits 0/1 = GP16/GP17.
    void scan(const Readings& adc, uint8_t buttons, uint32_t now, bool trackingOnly = false);
    void resumeMain() { overlay_ = false; dirty_ = true; }
    bool editing(uint32_t now);
    void showTestPatchReady();
    void resetPatchTarget();
    void beginPatchLoad(int slot, uint32_t now);
    bool pending() const { return controller_.hasPending(); }
    bool queueVcfProbe(mks70::Byte address, mks70::Byte value) { return controller_.queueVcfProbe(address, value); }
    void invalidate(mks70::Target target) { controller_.invalidate(target); }
    void applyEncoder(Parameter p, int change, uint32_t now);
    void selectThirdPot(int steps, uint16_t adc, uint32_t now);
    const mks70::EditBatch& prepare(uint32_t now) { return controller_.prepareEdits(now); }
    void sent(uint8_t count);
    bool paint(uint32_t now, ssd1309::Frame& frame);
    bool led(uint32_t now) const;
    uint8_t optionLeds(unsigned button, uint32_t now);
    mks70::Target target() const { return target_; }
    mks70::Byte editedTones() const { return controller_.editedTones(); }
    mks70::ControlView view(mks70::Byte address) const { return controller_.view(address); }
    mks70::ControlView view() const { return view(active_.address); }

private:
    void showControls(uint32_t now);
    void advance(Parameter parameter, uint32_t now);
    PanelMap map_;
    Parameter active_ = bindings::Unused;
    bool chordButtons_ = false;
    int thirdPot_ = -1;
    bool firstScan_ = true;
    bool rebasePots_ = false;
    mks70::PanelController controller_;
    mks70::Target target_ = mks70::Target::A;
    echo::SysExStream stream_;
    echo::Snapshot rack_ = echo::waiting(false);
    int patchRequest_ = -1;
    uint32_t patchStarted_ = 0;
    bool patchNumberSeen_ = false;
    bool midiSeen_ = false;
    bool visible_ = true;
    bool overlay_ = false;
    bool dirty_ = true;
    uint32_t lastEcho_ = 0, lastBlink_ = 0, lastGesture_ = 0, lastPaint_ = 0;
    uint8_t candidate_ = 0, held_ = 0;
    std::array<uint32_t, 2> changed_{};
    std::array<mks70::Indicator, 2> mixedFlash_{};
    std::array<ResponsivePot, 3> pots_{};
};

} // namespace bench
