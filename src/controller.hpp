#pragma once

#include "vecoven.hpp"

namespace mks70 {

enum class Source : Byte { Unknown, Sent, Rack };
enum class Pickup : Byte { Waiting, Align, Live, Relative, Direct, Stepped };
enum class ControlKind : Byte { Fader, Pot, Selector };

struct ControlDefinition {
    Byte address;
    Byte initial;
    ControlKind kind;
    Byte stride;
    Byte choices;
};

template <typename... Labels> constexpr Byte choiceCount(Labels...) { return sizeof...(Labels); }

inline constexpr ControlDefinition controls[]{
#define TONE_GROUP(label)
#define TONE_FADER(address, label, initial) {address, initial, ControlKind::Fader, 0, 0},
#define TONE_POT(address, label, initial) {address, initial, ControlKind::Pot, 0, 0},
#define TONE_SELECTOR(address, label, initial, stride, ...) \
    {address, initial, ControlKind::Selector, stride, choiceCount(__VA_ARGS__)},
#include "panel_controls.def"
#undef TONE_GROUP
#undef TONE_FADER
#undef TONE_POT
#undef TONE_SELECTOR
};
inline constexpr unsigned controlCount = sizeof(controls) / sizeof(controls[0]);
static_assert(controlCount == 44);

struct ToneValue {
    Byte value{};
    Source source{};
};

struct ControlView {
    Byte position{};
    Pickup pickup{};
    ToneValue tones[2]{};
};

struct EditBatch {
    static constexpr unsigned messageSize = 10;
    Byte messages[2][messageSize]{};
    Byte count{};
};

class PanelController {
public:
    constexpr PanelController(Byte overrideAddress = 0, Byte initial = 0) {
        for (unsigned index = 0; index < controlCount; ++index) {
            const auto& control = controls[index];
            state_[index].position = control.address == overrideAddress ? initial : control.initial;
        }
    }

    // Call from one event loop. Prepare, send and acknowledge a batch together.
    void resetLink(Byte channel);
    void invalidate(Target tones);
    void selectTarget(Target target);
    void setDirect(bool direct);
    void setPosition(Byte address, Byte value);
    void move(Byte address, Byte position);
    bool nudge(Byte address, int delta);
    void seed(Byte address, Target tone);

    bool startManual();
    void stop();
    bool hasPending() const;
    bool manualActive() const { return manualTone_ != 0; }
    Byte manualProgress() const { return manualProgress_; }

    Feedback receive(const Byte* message, unsigned length);
    MidiFrame recallPatch(Byte program) const { return vecoven::recall(channel_, program); }
    MidiFrame loadTone(Byte tone, Byte number) const { return vecoven::loadTone(channel_, tone, number); }
    const EditBatch& prepareEdits(uint32_t now);
    void completeEdits(Byte sentCount);

    ControlView view(Byte address) const;
    int nextChoice(Byte address) const;

private:
    struct ControlState {
        ToneValue tones[2]{};
        int pending[2]{-1, -1};
        Byte position{};
        bool aligned{};
        int pickupPosition{};
        int pickupValue{};
    };

    static int indexOf(Byte address);
    static bool validPosition(unsigned index, Byte value);
    void clearPending();
    void resetPickup();
    void updateFromRack(unsigned index, unsigned tone, Byte value);

    ControlState state_[controlCount]{};
    EditBatch batch_{};
    Byte manualValues_[controlCount]{};
    uint32_t lastSend_{};
    unsigned nextControl_{};
    Byte channel_{1};
    Byte manualTone_{};
    Byte manualProgress_{};
    Target target_{Target::A};
    bool direct_{};
    bool paced_{};
};

}
