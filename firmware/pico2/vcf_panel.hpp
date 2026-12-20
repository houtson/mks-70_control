#pragma once

#include "controller.hpp"
#include "display_echo.hpp"
#include "responsive_pot.hpp"

#include <array>

namespace bench {

// All state except the UART byte FIFO belongs to the foreground loop.
class VcfPanel {
public:
    static constexpr mks70::Byte channel = 3;
    // ADC0..2 in connector order. Address 0x24 is LFO depth.
    struct Parameter { mks70::Byte address; const char* label; };
    static constexpr std::array<Parameter, 3> parameters{{
        {0x22, "CUTOFF"}, {0x23, "RESONANCE"}, {0x25, "ENV DEPTH"}
    }};
    using Readings = std::array<uint16_t, parameters.size()>;
    static constexpr uint32_t overlayMs = 1800;

    VcfPanel() { controller_.resetLink(channel); }
    void receive(uint8_t byte, uint32_t now);
    void receiveError();
    // Buttons are active-high here after the GPIO inversion. Bits 0/1 = A/B.
    void scan(const Readings& adc, uint8_t buttons, uint32_t now);
    const mks70::EditBatch& prepare(uint32_t now) { return controller_.prepareEdits(now); }
    void sent(uint8_t count);
    bool paint(uint32_t now, ssd1309::Frame& frame);
    bool led(uint32_t now) const;
    mks70::Target target() const { return target_; }
    mks70::ControlView view(mks70::Byte address) const { return controller_.view(address); }
    mks70::ControlView view() const { return view(parameters[active_].address); }

private:
    void showControls(uint32_t now);
    mks70::PanelController controller_;
    mks70::Target target_ = mks70::Target::A;
    echo::SysExStream stream_;
    echo::Snapshot rack_ = echo::waiting(false);
    bool midiSeen_ = false;
    bool visible_ = true;
    bool overlay_ = false;
    bool dirty_ = true;
    uint32_t lastEcho_ = 0, lastBlink_ = 0, lastGesture_ = 0, lastPaint_ = 0;
    uint8_t candidate_ = 0, held_ = 0;
    uint32_t changed_ = 0;
    std::array<ResponsivePot, parameters.size()> pots_{};
    unsigned active_ = 0;
};

} // namespace bench
