#pragma once

#include "hidswitch/core/hid/HidInterfaceProfile.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>

namespace hidswitch::core::hid {

/// What a pointing device just reported, in its own terms.
///
/// Deliberately not a position on the screen. The device says how far it moved
/// and which buttons are down; turning that into a position is a decision about
/// speed, acceleration and which screen the pointer is on, and none of that
/// belongs to reading a report.
struct PointerMovement {
    std::int32_t deltaX = 0;
    std::int32_t deltaY = 0;

    /// Vertical scrolling, in detents.
    std::int32_t wheel = 0;

    /// Horizontal scrolling.
    std::int32_t pan = 0;

    std::uint8_t buttons = 0;

    /// True when the values are a position on the device's own surface rather
    /// than a movement — a graphics tablet or a touch screen.
    bool isAbsolutePosition = false;

    /// True when nothing changed. Composite keyboards that expose a pointer
    /// interface send these constantly while typing, and forwarding them would
    /// produce a stream of pointer reports that say nothing.
    [[nodiscard]] constexpr bool isIdle(std::uint8_t previousButtons) const noexcept {
        return deltaX == 0 && deltaY == 0 && wheel == 0 && pan == 0 && buttons == previousButtons;
    }
};

/// Reads a pointer report against the layout its descriptor declared.
class PointerReportDecoder {
public:
    /// Decodes `reportBody` using `mouse`.
    ///
    /// `previousButtons` is used when the descriptor declared no button field
    /// at all — a few devices report movement only — so that the buttons carry
    /// over rather than appearing to be released on every movement.
    ///
    /// Returns false when the interface has no pointer to decode.
    [[nodiscard]] static bool decode(util::Span<const std::byte> reportBody,
                                     const MouseProfile& mouse, std::uint8_t previousButtons,
                                     PointerMovement& destination) noexcept;

    /// Decodes the fixed layout of a boot-protocol mouse: buttons, then a
    /// signed movement per axis, then optionally a wheel.
    ///
    /// Used when the interface was switched to the boot protocol, where the
    /// layout is fixed by the specification and the descriptor no longer
    /// describes what arrives.
    [[nodiscard]] static bool decodeBootProtocol(util::Span<const std::byte> reportBody,
                                                 PointerMovement& destination) noexcept;
};

}  // namespace hidswitch::core::hid
