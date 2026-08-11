#pragma once

#include "hidswitch/util/EnumFlags.hpp"
#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace hidswitch::core::input {

/// The eight modifier keys, as the bits of the byte that carries them.
enum class KeyboardModifier : std::uint8_t {
    LeftControl  = 0x01,
    LeftShift    = 0x02,
    LeftAlt      = 0x04,
    LeftGui      = 0x08,
    RightControl = 0x10,
    RightShift   = 0x20,
    RightAlt     = 0x40,
    RightGui     = 0x80,
};

}  // namespace hidswitch::core::input

HIDSWITCH_DECLARE_FLAG_ENUM(hidswitch::core::input::KeyboardModifier);

namespace hidswitch::core::input {

using KeyboardModifiers = util::EnumFlags<KeyboardModifier>;

/// A keyboard report in the standard eight-byte layout.
///
/// This one type serves three purposes at once, and that is deliberate: it is
/// what a decoder produces from an attached keyboard, what travels to the other
/// board in a packet payload, and what the firmware sends to the computer as a
/// USB device. Keeping a single representation means input crosses the whole
/// firmware without ever being converted, and the layout is the boot-protocol
/// one so that no conversion is needed at either end either.
///
///     byte 0     modifier bits
///     byte 1     reserved, always zero
///     bytes 2-7  up to six keycodes, zero meaning an empty slot
///
/// Six keycodes is a limit of the format rather than a choice. A keyboard that
/// can report more — one with an N-key rollover matrix — has its extra keys
/// dropped here, which is exactly what such a keyboard's own firmware does when
/// asked to speak the boot protocol.
class KeyboardReport {
public:
    /// Keycodes one report can carry.
    static constexpr std::size_t kKeycodeCapacity = 6;

    /// Bytes on the wire, which is also sizeof(KeyboardReport).
    static constexpr std::size_t kWireSize = 8;

    constexpr KeyboardReport() noexcept = default;

    [[nodiscard]] constexpr KeyboardModifiers modifiers() const noexcept {
        return KeyboardModifiers::fromRaw(modifierBits_);
    }

    constexpr void setModifiers(KeyboardModifiers modifiers) noexcept {
        modifierBits_ = modifiers.raw();
    }

    /// Adds modifiers to those already held, which is how reports from several
    /// keyboards are merged.
    constexpr void addModifiers(KeyboardModifiers modifiers) noexcept {
        modifierBits_ = static_cast<std::uint8_t>(modifierBits_ | modifiers.raw());
    }

    /// The keycode in slot `index`, or zero when the slot is empty or the index
    /// is out of range.
    [[nodiscard]] constexpr std::uint8_t keycodeAt(std::size_t index) const noexcept {
        return index < kKeycodeCapacity ? keycodes_[index] : std::uint8_t{0};
    }

    /// Puts `keycode` in the first empty slot.
    ///
    /// Returns false when every slot is taken, or when the keycode is already
    /// present — merging two keyboards that both report the same key held must
    /// not consume two slots for it. A zero keycode is not a key and is
    /// rejected.
    constexpr bool addKeycode(std::uint8_t keycode) noexcept {
        if (keycode == 0 || containsKeycode(keycode)) {
            return false;
        }

        for (std::uint8_t& slot : keycodes_) {
            if (slot == 0) {
                slot = keycode;
                return true;
            }
        }

        return false;
    }

    [[nodiscard]] constexpr bool containsKeycode(std::uint8_t keycode) const noexcept {
        if (keycode == 0) {
            return false;
        }

        for (const std::uint8_t slot : keycodes_) {
            if (slot == keycode) {
                return true;
            }
        }

        return false;
    }

    /// How many slots hold a key.
    [[nodiscard]] constexpr std::size_t keycodeCount() const noexcept {
        std::size_t held = 0;

        for (const std::uint8_t slot : keycodes_) {
            if (slot != 0) {
                ++held;
            }
        }

        return held;
    }

    /// True when nothing at all is held. This is the report sent to release
    /// everything when control moves to the other computer.
    [[nodiscard]] constexpr bool isEmpty() const noexcept {
        return modifierBits_ == 0 && keycodeCount() == 0;
    }

    constexpr void clear() noexcept { *this = KeyboardReport{}; }

    /// The report as the eight bytes that travel on the wire.
    [[nodiscard]] std::array<std::byte, kWireSize> toWireBytes() const noexcept;

    /// Rebuilds a report from those eight bytes. A shorter input yields an
    /// empty report rather than reading past the end.
    [[nodiscard]] static KeyboardReport fromWireBytes(util::Span<const std::byte> bytes) noexcept;

    friend constexpr bool operator==(const KeyboardReport& left,
                                     const KeyboardReport& right) noexcept {
        if (left.modifierBits_ != right.modifierBits_) {
            return false;
        }

        // Compared element by element rather than with std::array's own
        // operator, which is not constexpr until C++20.
        for (std::size_t index = 0; index < kKeycodeCapacity; ++index) {
            if (left.keycodes_[index] != right.keycodes_[index]) {
                return false;
            }
        }

        return true;
    }

    friend constexpr bool operator!=(const KeyboardReport& left,
                                     const KeyboardReport& right) noexcept {
        return !(left == right);
    }

private:
    std::uint8_t modifierBits_ = 0;

    /// Reserved by the boot protocol and always zero. Present because it
    /// occupies a byte on the wire, not because anything reads it.
    std::uint8_t reserved_ = 0;

    std::array<std::uint8_t, kKeycodeCapacity> keycodes_{};
};

// The layout is the wire format, so a report is copied into a packet payload
// with no conversion step that could disagree with it.
static_assert(sizeof(KeyboardReport) == KeyboardReport::kWireSize,
              "the report layout is the wire format and must stay eight bytes");
static_assert(std::is_trivially_copyable_v<KeyboardReport>,
              "reports are copied into packets and queues by value");

}  // namespace hidswitch::core::input
