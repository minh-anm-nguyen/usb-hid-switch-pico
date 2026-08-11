#pragma once

#include "hidswitch/usb/UsbIdentity.hpp"

#include <cstdint>

namespace hidswitch::usb {

/// What shape the device presents to the computer.
///
/// Decided once, before the USB stack starts, and never afterwards: a computer
/// reads the descriptors when the device is plugged in and does not ask again.
/// Changing shape therefore means restarting into the other mode, which is why
/// entering configuration mode reboots the device.
enum class DevicePersonality : std::uint8_t {
    /// A keyboard and two pointers. What the device is nearly all of the time.
    Normal,

    /// The same, plus a settings interface and a small disk holding the page
    /// that drives it.
    Configuration,
};

/// Chooses which shape the descriptors describe.
///
/// Must be called before the USB stack is started. The stack asks for
/// descriptors from an interrupt as soon as the computer starts enumerating,
/// and by then the answer has to be settled.
void selectPersonality(DevicePersonality personality) noexcept;

[[nodiscard]] DevicePersonality currentPersonality() noexcept;

[[nodiscard]] constexpr bool isConfigurationMode(DevicePersonality personality) noexcept {
    return personality == DevicePersonality::Configuration;
}

}  // namespace hidswitch::usb
