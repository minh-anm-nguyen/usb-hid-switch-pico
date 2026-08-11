#pragma once

#include "hidswitch/core/switching/ScreenLayout.hpp"

#include <cstdint>

namespace hidswitch::core::switching {

/// What should happen when the pointer presses against the edge of a screen.
struct SwitchDecision {
    enum class Kind : std::uint8_t {
        /// Nothing. The pointer stays where it is, pressed against the edge.
        Stay,

        /// Hand control to the other computer.
        ChangeComputer,

        /// Move to another of this computer's own virtual desktops.
        ChangeVirtualDesktop,
    };

    Kind kind = Kind::Stay;

    /// The direction the pointer was travelling, which decides which edge of
    /// the destination it should arrive on.
    ScreenEdge direction = ScreenEdge::None;

    /// For a virtual desktop change, the screen being moved to.
    std::uint32_t targetScreenIndex = 1;

    [[nodiscard]] constexpr bool changesAnything() const noexcept { return kind != Kind::Stay; }
};

/// Decides what pressing against a screen edge should do.
///
/// This is the rule that makes the whole device work, and it is worth stating
/// plainly because the arrangement it encodes is not obvious. Screen index 1
/// adjoins the border between the two computers; higher indices run away from
/// it. So there are exactly three cases:
///
///   * Travelling towards the other computer, from screen 1 — the pointer is at
///     the border, and control changes hands.
///   * Travelling towards the other computer, from any further screen — the
///     pointer moves one screen inwards, towards the border.
///   * Travelling away from the other computer, with a screen left to move to —
///     the pointer moves one screen outwards.
///
/// Everything else leaves the pointer where it is.
///
/// The decision is a pure function of the layout, the direction and the
/// conditions. Nothing is changed here and nothing is sent; the caller acts on
/// the answer. That is what makes every branch of it testable without a device.
class ScreenSwitchArbiter {
public:
    /// State that can block a switch that would otherwise happen.
    struct Conditions {
        /// The user has explicitly locked switching, so that neither the mouse
        /// nor the pointer's position can move control.
        bool switchingLocked = false;

        /// Gaming mode: the pointer is passed through as relative movement and
        /// never leaves the current computer, so that aiming in a game does not
        /// throw the cursor onto the other machine.
        bool gamingMode = false;

        /// A mouse button is held. Dragging something to the edge of the screen
        /// is a normal thing to do, and switching mid-drag would drop whatever
        /// was being dragged. This blocks only the change of computer, not the
        /// move between one computer's own desktops, where the drag continues.
        bool mouseButtonHeld = false;
    };

    /// Decides what the given edge press should do.
    [[nodiscard]] static SwitchDecision decide(const ScreenLayout& layout, ScreenEdge edgePressed,
                                               const Conditions& conditions) noexcept;
};

}  // namespace hidswitch::core::switching
