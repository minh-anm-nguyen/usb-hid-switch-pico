#pragma once

#include "hidswitch/core/input/ScreenGeometry.hpp"
#include "hidswitch/util/ByteAccess.hpp"
#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace hidswitch::core::input {

/// How the coordinates in a report should be read.
enum class PointerMode : std::uint8_t {
    /// A position on the screen grid. The normal case, and what makes
    /// switching possible.
    Absolute = 0,

    /// A movement since the last report. Needed where absolute positioning
    /// gets in the way: moving between virtual desktops on some systems, and
    /// gaming mode, where a game reading raw movement must not be handed a
    /// position instead.
    Relative = 1,
};

/// A pointer report, in the eight-byte layout it travels in.
///
/// The bytes are held as bytes and read through accessors rather than declared
/// as a packed structure. A packed structure with sixteen-bit fields at odd
/// offsets means unaligned loads, which fault outright on the target's core;
/// assembling the values byte by byte is correct everywhere and compiles to the
/// same thing on hosts where alignment does not matter.
///
///     byte 0    buttons, one bit each
///     bytes 1-2 x, signed, little-endian
///     bytes 3-4 y, signed, little-endian
///     byte 5    vertical scroll
///     byte 6    horizontal scroll
///     byte 7    pointer mode
class MouseReport {
public:
    static constexpr std::size_t kWireSize = 8;

    static constexpr std::size_t kButtonsOffset = 0;
    static constexpr std::size_t kHorizontalOffset = 1;
    static constexpr std::size_t kVerticalOffset = 3;
    static constexpr std::size_t kWheelOffset = 5;
    static constexpr std::size_t kPanOffset = 6;
    static constexpr std::size_t kModeOffset = 7;

    constexpr MouseReport() noexcept = default;

    /// A report placing the pointer at an absolute position.
    [[nodiscard]] static MouseReport atPosition(ScreenPosition position,
                                                std::uint8_t buttons = 0) noexcept;

    /// A report describing a movement rather than a position.
    [[nodiscard]] static MouseReport ofMovement(std::int16_t deltaX, std::int16_t deltaY,
                                                std::uint8_t buttons = 0) noexcept;

    [[nodiscard]] std::uint8_t buttons() const noexcept;
    void setButtons(std::uint8_t buttons) noexcept;

    [[nodiscard]] std::int16_t horizontal() const noexcept;
    void setHorizontal(std::int16_t value) noexcept;

    [[nodiscard]] std::int16_t vertical() const noexcept;
    void setVertical(std::int16_t value) noexcept;

    /// Vertical scrolling, in detents.
    [[nodiscard]] std::int8_t wheel() const noexcept;
    void setWheel(std::int8_t value) noexcept;

    /// Horizontal scrolling.
    [[nodiscard]] std::int8_t pan() const noexcept;
    void setPan(std::int8_t value) noexcept;

    [[nodiscard]] PointerMode mode() const noexcept;
    void setMode(PointerMode mode) noexcept;

    /// True when nothing at all is being reported, so the report can be
    /// dropped instead of waking the computer for no reason.
    [[nodiscard]] bool isIdle() const noexcept;

    [[nodiscard]] constexpr util::Span<const std::byte> wireBytes() const noexcept {
        return util::Span<const std::byte>(bytes_.data(), bytes_.size());
    }

    /// Rebuilds a report from the bytes that arrived. A short payload yields an
    /// empty report rather than reading past the end.
    [[nodiscard]] static MouseReport fromWireBytes(util::Span<const std::byte> bytes) noexcept;

    friend constexpr bool operator==(const MouseReport& left, const MouseReport& right) noexcept {
        // Compared element by element rather than with std::array's own
        // operator, which is not constexpr until C++20.
        for (std::size_t index = 0; index < kWireSize; ++index) {
            if (left.bytes_[index] != right.bytes_[index]) {
                return false;
            }
        }

        return true;
    }

    friend constexpr bool operator!=(const MouseReport& left, const MouseReport& right) noexcept {
        return !(left == right);
    }

private:
    std::array<std::byte, kWireSize> bytes_{};
};

}  // namespace hidswitch::core::input
