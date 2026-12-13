#pragma once

#include "controller.hpp"

namespace mks70 {

using CutoffView = ControlView;

// Compatibility adapter for the original cutoff-only bench page.
class CutoffController {
public:
    void resetLink(Byte channel) { controller_.resetLink(channel); }
    void selectTarget(Target target) { controller_.selectTarget(target); }
    void move(Byte position) { controller_.move(address, position); }
    void seed(Target tone) { controller_.seed(address, tone); }

    bool receive(const Byte* message, unsigned length) {
        const auto feedback = controller_.receive(message, length);
        return feedback.kind == FeedbackKind::Recall || feedback.kind == FeedbackKind::Snapshot ||
               feedback.kind == FeedbackKind::Edit;
    }
    const EditBatch& prepareEdits(uint32_t now) { return controller_.prepareEdits(now); }
    void completeEdits(Byte sentCount) { controller_.completeEdits(sentCount); }
    CutoffView view() const { return controller_.view(address); }

private:
    static constexpr Byte address = 0x22;
    PanelController controller_{address, 64};
};

}
