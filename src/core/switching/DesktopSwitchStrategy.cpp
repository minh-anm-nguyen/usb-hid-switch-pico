#include "hidswitch/core/switching/DesktopSwitchStrategy.hpp"

#include "hidswitch/core/input/ScreenGeometry.hpp"

namespace hidswitch::core::switching {

using input::kMaximumScreenCoordinate;
using input::kMinimumScreenCoordinate;
using input::MouseReport;
using input::ScreenPosition;

ScreenEdge IDesktopSwitchStrategy::entryEdgeFor(ScreenEdge direction) noexcept {
    switch (direction) {
        case ScreenEdge::Left:
            return ScreenEdge::Right;

        case ScreenEdge::Right:
            return ScreenEdge::Left;

        default:
            return ScreenEdge::None;
    }
}

DesktopSwitchPlan ContinuousDesktopSwitchStrategy::planSwitch(
    ScreenEdge direction, std::uint32_t /*targetScreenIndex*/,
    std::uint8_t /*heldButtons*/) const noexcept {
    DesktopSwitchPlan plan;
    plan.entryEdge = entryEdgeFor(direction);
    return plan;
}

DesktopSwitchPlan WindowsDesktopSwitchStrategy::planSwitch(
    ScreenEdge direction, std::uint32_t targetScreenIndex,
    std::uint8_t /*heldButtons*/) const noexcept {
    DesktopSwitchPlan plan;
    plan.entryEdge = entryEdgeFor(direction);

    // Screen one is the desktop an absolute position addresses; anything
    // further out can only be held by sending relative movement, since stating
    // a position would drag the pointer back to the desktop in view.
    plan.useRelativePointer = targetScreenIndex > 1;

    return plan;
}

DesktopSwitchPlan MacOsDesktopSwitchStrategy::planSwitch(ScreenEdge direction,
                                                         std::uint32_t /*targetScreenIndex*/,
                                                         std::uint8_t heldButtons) const noexcept {
    DesktopSwitchPlan plan;
    plan.entryEdge = entryEdgeFor(direction);

    if (direction != ScreenEdge::Left && direction != ScreenEdge::Right) {
        return plan;
    }

    // Placed at the vertical middle of the edge rather than at the pointer's
    // current height, so that desktops of different heights all have something
    // at the crossing point.
    const ScreenPosition edgeMiddle{
        direction == ScreenEdge::Left ? kMinimumScreenCoordinate : kMaximumScreenCoordinate,
        kMaximumScreenCoordinate / 2};

    plan.reports.pushBack(MouseReport::atPosition(edgeMiddle, heldButtons));

    const std::int16_t nudge = direction == ScreenEdge::Left ? -kNudgeDistance : kNudgeDistance;

    // No buttons on the relative movements, even mid-drag. A button repeated on
    // the relative interface would be left pressed there when the absolute
    // interface releases it, leaving the pointer stuck down afterwards.
    for (std::size_t step = 0; step < kNudgeCount; ++step) {
        plan.reports.pushBack(MouseReport::ofMovement(nudge, 0, 0));
    }

    return plan;
}

const IDesktopSwitchStrategy& DesktopSwitchStrategySelector::forOperatingSystem(
    OperatingSystem operatingSystem) const noexcept {
    switch (operatingSystem) {
        case OperatingSystem::MacOs:
            return macOs_;

        case OperatingSystem::Windows:
            return windows_;

        case OperatingSystem::Linux:
        case OperatingSystem::Android:
        case OperatingSystem::Other:
            break;
    }

    // Anything unrecognised gets the strategy that does nothing, which is the
    // one that cannot make matters worse.
    return continuous_;
}

}  // namespace hidswitch::core::switching
