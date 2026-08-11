#include "hidswitch/core/switching/ScreenSwitchArbiter.hpp"

namespace hidswitch::core::switching {

SwitchDecision ScreenSwitchArbiter::decide(const ScreenLayout& layout, ScreenEdge edgePressed,
                                           const Conditions& conditions) noexcept {
    SwitchDecision decision;
    decision.direction = edgePressed;
    decision.targetScreenIndex = layout.activeScreenIndex;

    if (edgePressed != ScreenEdge::Left && edgePressed != ScreenEdge::Right) {
        return decision;
    }

    // Both of these mean the pointer stays on this computer whatever it does,
    // so no edge press can move it. Checked before anything else, because they
    // are the user saying "leave this alone".
    if (conditions.switchingLocked || conditions.gamingMode) {
        return decision;
    }

    const bool travellingTowardsOtherComputer = (layout.side != edgePressed);

    if (travellingTowardsOtherComputer) {
        if (!layout.isOnBorderScreen()) {
            // Still on one of this computer's outer screens: move one inwards,
            // towards the border.
            decision.kind = SwitchDecision::Kind::ChangeVirtualDesktop;
            decision.targetScreenIndex = layout.activeScreenIndex - 1;
            return decision;
        }

        // At the border. Handing control over now would drop whatever is being
        // dragged, so a held button blocks this — and only this. Moving between
        // one computer's own desktops mid-drag is fine and stays allowed.
        if (conditions.mouseButtonHeld) {
            return decision;
        }

        decision.kind = SwitchDecision::Kind::ChangeComputer;
        return decision;
    }

    // Travelling away from the other computer. Possible only while this
    // computer has a screen further out to move to.
    if (layout.hasScreenFurtherOut()) {
        decision.kind = SwitchDecision::Kind::ChangeVirtualDesktop;
        decision.targetScreenIndex = layout.activeScreenIndex + 1;
    }

    return decision;
}

}  // namespace hidswitch::core::switching
