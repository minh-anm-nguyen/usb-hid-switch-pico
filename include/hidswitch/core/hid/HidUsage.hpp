#pragma once

#include <cstdint>

namespace hidswitch::core::hid {

/// The usage pages this firmware recognises.
///
/// A HID report descriptor names everything it contains by a (page, usage)
/// pair. The page says which vocabulary the usage is drawn from — and it has to,
/// because the numbers collide: usage 0x01 is a pointer on the desktop page and
/// a consumer control on the consumer page. Every comparison in the profile
/// builder therefore has to test both halves, and giving the page a type is what
/// stops one of them being forgotten.
enum class UsagePage : std::uint16_t {
    Undefined      = 0x0000,
    GenericDesktop = 0x0001,
    Simulation     = 0x0002,
    Keyboard       = 0x0007,
    Led            = 0x0008,
    Button         = 0x0009,
    Consumer       = 0x000C,
    Digitizer      = 0x000D,
    VendorDefined  = 0xFF00,
};

/// Usages on the generic desktop page.
enum class DesktopUsage : std::uint16_t {
    Pointer       = 0x0001,
    Mouse         = 0x0002,
    Keyboard      = 0x0006,
    Keypad        = 0x0007,
    X             = 0x0030,
    Y             = 0x0031,
    Wheel         = 0x0038,
    SystemControl = 0x0080,
};

/// Usages on the consumer page.
enum class ConsumerUsage : std::uint16_t {
    ConsumerControl = 0x0001,

    /// Horizontal scrolling. Lives on the consumer page even though it is
    /// reported by mice, which is why a mouse descriptor switches pages
    /// partway through.
    AcPan = 0x0238,
};

/// Keyboard usages the firmware reasons about by name.
enum class KeyboardUsage : std::uint16_t {
    /// First of the eight modifier usages. Their presence inside a field's
    /// usage range is how a modifier byte is told apart from a key array.
    LeftControl = 0x00E0,
    RightGui    = 0x00E7,
};

/// Collection types, as carried by a Collection main item.
enum class CollectionType : std::uint8_t {
    Physical    = 0x00,
    Application = 0x01,
    Logical     = 0x02,
    Report      = 0x03,
};

[[nodiscard]] constexpr std::uint16_t toValue(UsagePage page) noexcept {
    return static_cast<std::uint16_t>(page);
}

[[nodiscard]] constexpr std::uint16_t toValue(DesktopUsage usage) noexcept {
    return static_cast<std::uint16_t>(usage);
}

[[nodiscard]] constexpr std::uint16_t toValue(ConsumerUsage usage) noexcept {
    return static_cast<std::uint16_t>(usage);
}

[[nodiscard]] constexpr std::uint16_t toValue(KeyboardUsage usage) noexcept {
    return static_cast<std::uint16_t>(usage);
}

}  // namespace hidswitch::core::hid
