#pragma once

#include "hidswitch/core/input/ScreenGeometry.hpp"

#include <cstdint>

namespace hidswitch::core::input {

/// Keeps track of where the pointer is on the screen grid.
///
/// The firmware has to hold this itself. It presents an absolute pointing
/// device to the computer, so every report states a position rather than a
/// movement, and there is nowhere else that position could come from. Knowing
/// it is also what makes switching possible at all: reaching the edge of one
/// screen is the signal to hand control to the other computer, and the pointer
/// then has to appear on the far edge of that one.
///
/// Movement saturates at the edges rather than wrapping. A pointer that
/// reappeared on the opposite side after being pushed too far would be
/// unusable, and an accelerated flick overshoots the grid routinely.
class PointerPositionTracker {
public:
    /// What a movement did, beyond changing the position.
    struct MovementOutcome {
        ScreenPosition position;

        /// The edge the movement pressed against, meaning it asked to go
        /// further than the screen allows. This is what the switching logic
        /// acts on; it is reported here rather than decided here, because
        /// whether to act on it depends on configuration this class knows
        /// nothing about.
        ScreenEdge edgePressed = ScreenEdge::None;
    };

    constexpr PointerPositionTracker() noexcept = default;

    [[nodiscard]] constexpr ScreenPosition position() const noexcept { return position_; }

    /// Places the pointer, clamping to the grid.
    constexpr void setPosition(ScreenPosition position) noexcept {
        position_.x = clampToScreen(position.x);
        position_.y = clampToScreen(position.y);
    }

    /// Moves the pointer by an already-scaled offset.
    ///
    /// `horizontalThreshold` is how far past the edge the pointer must be
    /// pushed before the movement counts as pressing against it. Zero means the
    /// edge is reported as soon as it is reached; a larger value means the user
    /// has to push deliberately, which stops the pointer slipping onto the
    /// other computer while aiming for something near the edge.
    constexpr MovementOutcome moveBy(std::int32_t offsetX, std::int32_t offsetY,
                                     std::int32_t horizontalThreshold = 0) noexcept {
        MovementOutcome outcome;

        const std::int64_t requestedX = static_cast<std::int64_t>(position_.x) + offsetX;
        const std::int64_t requestedY = static_cast<std::int64_t>(position_.y) + offsetY;

        // A movement of zero cannot press against anything, however close to
        // the edge the pointer already sits. Without this a stationary pointer
        // resting on the edge would switch computers repeatedly.
        if (offsetX < 0 && requestedX < kMinimumScreenCoordinate - horizontalThreshold) {
            outcome.edgePressed = ScreenEdge::Left;
        } else if (offsetX > 0 && requestedX > kMaximumScreenCoordinate + horizontalThreshold) {
            outcome.edgePressed = ScreenEdge::Right;
        }

        position_.x = clampToScreen(requestedX);
        position_.y = clampToScreen(requestedY);
        outcome.position = position_;

        return outcome;
    }

    /// Puts the pointer on the given edge, keeping its height.
    ///
    /// Used when control arrives from the other computer: the pointer enters on
    /// the side it was pushed towards, so the movement looks continuous across
    /// the two screens.
    constexpr void placeOnEdge(ScreenEdge edge) noexcept {
        switch (edge) {
            case ScreenEdge::Left:
                position_.x = kMinimumScreenCoordinate;
                break;

            case ScreenEdge::Right:
                position_.x = kMaximumScreenCoordinate;
                break;

            case ScreenEdge::Middle:
                position_.x = kMaximumScreenCoordinate / 2;
                break;

            case ScreenEdge::None:
                break;
        }
    }

private:
    ScreenPosition position_;
};

}  // namespace hidswitch::core::input
