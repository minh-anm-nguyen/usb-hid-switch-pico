#include "hidswitch/core/screensaver/ScreensaverPattern.hpp"

namespace hidswitch::core::screensaver {

using input::kMaximumScreenCoordinate;
using input::kMinimumScreenCoordinate;
using input::MouseReport;
using input::ScreenCoordinate;

namespace {

/// Advances one axis, reversing direction at either edge.
void advanceAndBounce(ScreenCoordinate& position, ScreenCoordinate& step) noexcept {
    const ScreenCoordinate next = position + step;

    if (next < kMinimumScreenCoordinate || next > kMaximumScreenCoordinate) {
        step = -step;
    }

    position = input::clampToScreen(position + step);
}

}  // namespace

MouseReport BouncingPointerPattern::nextMovement() noexcept {
    advanceAndBounce(position_.x, horizontalStep_);
    advanceAndBounce(position_.y, verticalStep_);

    return MouseReport::atPosition(position_);
}

void BouncingPointerPattern::reset() noexcept {
    position_ = input::ScreenPosition{};
    horizontalStep_ = kHorizontalStep;
    verticalStep_ = kVerticalStep;
}

MouseReport TwitchingPointerPattern::nextMovement() noexcept {
    const std::int16_t distance = movingDown_ ? kTwitchDistance : -kTwitchDistance;
    movingDown_ = !movingDown_;

    return MouseReport::ofMovement(0, distance);
}

void TwitchingPointerPattern::reset() noexcept {
    movingDown_ = true;
}

}  // namespace hidswitch::core::screensaver
