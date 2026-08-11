#pragma once

#include <cstddef>
#include <cstdint>

namespace hidswitch::usb {

/// How the device presents itself, and which report goes where.
///
/// The identifiers and report numbers are compatibility surface: they are what
/// the browser-based configuration page opens the device by, and what a
/// computer remembers about it between sessions. They match the firmware this
/// project reimplements, so the same configuration page works with either.

/// The interfaces the device offers.
///
/// The order is fixed: a computer refers to an interface by its number, so
/// inserting one in the middle would silently renumber the rest.
enum class InterfaceNumber : std::uint8_t {
    /// Keyboard, absolute pointer, media keys and power keys. Everything the
    /// computer normally receives.
    PrimaryHid = 0,

    /// A second pointer, reporting movement rather than position.
    ///
    /// Separate because a single HID interface cannot describe both: an
    /// absolute and a relative pointer are different devices as far as the
    /// operating system is concerned, and switching between them is what makes
    /// virtual desktops and gaming mode work.
    RelativePointer = 1,

    /// Where the configuration page sends and receives settings. Present only
    /// in configuration mode, so that there is nothing to talk to the rest of
    /// the time.
    Configuration = 2,

    /// A small disk holding the configuration page itself. Also only present in
    /// configuration mode.
    ConfigurationDisk = 3,
};

/// Which report is which, within an interface.
enum class ReportId : std::uint8_t {
    Keyboard = 1,
    AbsolutePointer = 2,
    ConsumerControl = 3,
    SystemControl = 4,
    RelativePointer = 5,
    Configuration = 6,
};

[[nodiscard]] constexpr std::uint8_t toValue(InterfaceNumber interface) noexcept {
    return static_cast<std::uint8_t>(interface);
}

[[nodiscard]] constexpr std::uint8_t toValue(ReportId report) noexcept {
    return static_cast<std::uint8_t>(report);
}

/// Vendor and product identifiers.
///
/// Two pairs, because the device is a different thing in configuration mode: it
/// gains interfaces and loses none, and a computer that had already learned the
/// old shape would otherwise refuse to look again. A separate identity makes it
/// a new device as far as the computer is concerned, which is exactly what is
/// wanted.
namespace identity {

/// Normal operation. From the community-run identifier pool, which is where a
/// project without its own vendor allocation is meant to draw from.
inline constexpr std::uint16_t kVendorId = 0x1209;
inline constexpr std::uint16_t kProductId = 0xC000;

/// Configuration mode. Uses the identifiers Raspberry Pi publishes for
/// third-party devices built on their silicon.
inline constexpr std::uint16_t kConfigurationVendorId = 0x2E8A;
inline constexpr std::uint16_t kConfigurationProductId = 0x107C;

}  // namespace identity

/// Payload sizes, in bytes, of the reports the device sends.
namespace reportSize {

/// A keyboard report: modifiers, a reserved byte, six keycodes.
inline constexpr std::size_t kKeyboard = 8;

/// A pointer report: buttons, two coordinates, two scroll axes, a mode byte.
inline constexpr std::size_t kPointer = 8;

/// Two media key usages, sixteen bits each.
inline constexpr std::size_t kConsumerControl = 4;

/// One power key usage.
inline constexpr std::size_t kSystemControl = 1;

/// A whole serial frame, so that a message can be handed to the peer board
/// unchanged.
inline constexpr std::size_t kConfiguration = 12;

}  // namespace reportSize

}  // namespace hidswitch::usb
