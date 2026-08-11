#pragma once

#include "hidswitch/core/input/ScreenGeometry.hpp"

#include <cstdint>

namespace hidswitch::core::switching {

using input::ScreenCoordinate;
using input::ScreenEdge;

/// Which operating system a computer runs.
///
/// The firmware would rather not know, but moving between virtual desktops
/// needs a different trick on each one and there is no way to discover it
/// automatically. The numeric values are part of the stored configuration and
/// must not change.
enum class OperatingSystem : std::uint8_t {
    Linux   = 1,
    MacOs   = 2,
    Windows = 3,
    Android = 4,
    Other   = 255,
};

/// Where the pointer should be left on the computer being handed away.
///
/// Parking it out of the way stops it hovering over something on a screen
/// nobody is looking at — a tooltip that never closes, a window that keeps
/// focus follow. The values are stored in the configuration.
enum class MouseParkPosition : std::uint8_t {
    Top      = 0,
    Bottom   = 1,
    Previous = 2,
};

/// The vertical extent of a screen within the coordinate grid.
///
/// Two monitors of different heights both span the full grid, so the same
/// coordinate sits at a different physical height on each. Recording where the
/// usable part of each screen lies lets the pointer keep its height as it
/// crosses between them, instead of jumping up or down at the boundary. The
/// user calibrates this with a hotkey, one screen at a time.
struct ScreenBorder {
    ScreenCoordinate top = input::kMinimumScreenCoordinate;
    ScreenCoordinate bottom = input::kMaximumScreenCoordinate;

    /// The usable height, in grid units.
    [[nodiscard]] constexpr ScreenCoordinate extent() const noexcept { return bottom - top; }
};

/// How one computer's screens are arranged, from the firmware's point of view.
///
///        .---------.    .---------.  |  .---------.    .---------.
///       ||   B2    ||  ||   B1    || | ||   A1    ||  ||   A2    ||
///       ||  extra  ||  ||  main   || | ||  main   ||  ||  extra  ||
///        '---------'    '---------'  |  '---------'    '---------'
///                                 border
///
/// Screen index 1 is always the one adjoining the border between the two
/// computers, and higher indices run away from it. That is what makes the
/// switching rule simple: reaching the outer edge of screen 1, travelling
/// towards the border, is the only movement that hands control to the other
/// computer. Every other edge crossing moves between that computer's own
/// virtual desktops.
struct ScreenLayout {
    /// Which side of the pair this computer's screens sit on.
    ScreenEdge side = ScreenEdge::Right;

    /// How many virtual desktops or monitors this computer has. One means the
    /// pointer never moves between desktops, only between computers.
    std::uint32_t screenCount = 1;

    /// Which of them the pointer is on now, counting from one at the border.
    std::uint32_t activeScreenIndex = 1;

    OperatingSystem operatingSystem = OperatingSystem::Linux;

    ScreenBorder border;

    MouseParkPosition parkPosition = MouseParkPosition::Previous;

    /// True when the pointer is on the screen that adjoins the other computer.
    [[nodiscard]] constexpr bool isOnBorderScreen() const noexcept {
        return activeScreenIndex <= 1;
    }

    /// True when there is another of this computer's own screens further from
    /// the border.
    [[nodiscard]] constexpr bool hasScreenFurtherOut() const noexcept {
        return activeScreenIndex < screenCount;
    }
};

/// Maps a height on one screen onto the equivalent height on another.
///
/// Both screens span the full coordinate grid whatever their real size, so a
/// coordinate halfway down a tall screen and the same coordinate on a short one
/// are at different physical heights. Rescaling through the calibrated borders
/// keeps the pointer at the height the hand left it at, which is what makes
/// the crossing feel like one continuous desktop.
///
/// A height outside the source screen's calibrated band clamps to the nearest
/// end rather than extrapolating past the target's edge.
[[nodiscard]] ScreenCoordinate mapHeightBetweenScreens(ScreenCoordinate height,
                                                       const ScreenBorder& from,
                                                       const ScreenBorder& to) noexcept;

}  // namespace hidswitch::core::switching
