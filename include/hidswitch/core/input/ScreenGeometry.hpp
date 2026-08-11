#pragma once

#include <cstdint>

namespace hidswitch::core::input {

/// A position along one screen axis.
///
/// The firmware presents itself to the computer as an absolute pointing device
/// rather than a mouse, and reports a position on a fixed grid instead of a
/// movement. That is what makes switching work at all: a relative mouse has no
/// notion of where the pointer is, so there would be no way to know it had
/// reached the edge of the screen, and no way to place it on the far edge of
/// the next one.
///
/// The grid runs from zero to 32767 on both axes regardless of the monitor's
/// real resolution, which the firmware never learns and does not need to.
using ScreenCoordinate = std::int32_t;

/// Left or top edge of the grid.
inline constexpr ScreenCoordinate kMinimumScreenCoordinate = 0;

/// Right or bottom edge of the grid. Fixed by the HID report descriptor, which
/// declares a logical maximum of 32767 for both axes.
inline constexpr ScreenCoordinate kMaximumScreenCoordinate = 32767;

/// A point on that grid.
struct ScreenPosition {
    ScreenCoordinate x = kMinimumScreenCoordinate;
    ScreenCoordinate y = kMinimumScreenCoordinate;

    friend constexpr bool operator==(ScreenPosition left, ScreenPosition right) noexcept {
        return left.x == right.x && left.y == right.y;
    }

    friend constexpr bool operator!=(ScreenPosition left, ScreenPosition right) noexcept {
        return !(left == right);
    }
};

/// A horizontal direction, used both for which way the pointer is travelling
/// and for which side of the pair a computer's screen sits on.
///
/// The numeric values are part of the stored configuration and are fixed:
/// a device that has already saved its settings must read them back the same
/// way after a firmware update.
enum class ScreenEdge : std::uint8_t {
    None   = 0,
    Left   = 1,
    Right  = 2,
    Middle = 3,
};

/// Clamps a coordinate to the grid.
///
/// Takes a wider type than it returns because callers add a scaled movement to
/// a position before clamping, and that sum can exceed the coordinate range by
/// a long way — an accelerated flick of a high-resolution mouse easily
/// overshoots — which must saturate rather than wrap.
[[nodiscard]] constexpr ScreenCoordinate clampToScreen(std::int64_t value) noexcept {
    if (value < kMinimumScreenCoordinate) {
        return kMinimumScreenCoordinate;
    }

    if (value > kMaximumScreenCoordinate) {
        return kMaximumScreenCoordinate;
    }

    return static_cast<ScreenCoordinate>(value);
}

}  // namespace hidswitch::core::input
