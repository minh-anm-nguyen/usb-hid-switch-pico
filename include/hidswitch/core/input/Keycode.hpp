#pragma once

#include <cstdint>

namespace hidswitch::core::input {

/// Keycodes from the HID keyboard usage page.
///
/// Only the ones this firmware names appear here: the letters and function
/// keys that hotkeys are built from, and the few special keys with behaviour of
/// their own. Everything else passes through as a number without the firmware
/// ever needing to know what it is.
///
/// The values are the usage codes themselves, so a keycode read out of a report
/// converts to one of these directly.
enum class Keycode : std::uint8_t {
    None = 0x00,

    A = 0x04,
    B = 0x05,
    C = 0x06,
    D = 0x07,
    E = 0x08,
    F = 0x09,
    G = 0x0A,
    H = 0x0B,
    I = 0x0C,
    J = 0x0D,
    K = 0x0E,
    L = 0x0F,
    M = 0x10,
    N = 0x11,
    O = 0x12,
    P = 0x13,
    Q = 0x14,
    R = 0x15,
    S = 0x16,
    T = 0x17,
    U = 0x18,
    V = 0x19,
    W = 0x1A,
    X = 0x1B,
    Y = 0x1C,
    Z = 0x1D,

    Enter  = 0x28,
    Escape = 0x29,
    Tab    = 0x2B,
    Space  = 0x2C,

    /// The default key for switching computers. Chosen because it is easy to
    /// reach and rarely wanted for its original purpose.
    CapsLock = 0x39,

    F1  = 0x3A,
    F2  = 0x3B,
    F3  = 0x3C,
    F4  = 0x3D,
    F5  = 0x3E,
    F6  = 0x3F,
    F7  = 0x40,
    F8  = 0x41,
    F9  = 0x42,
    F10 = 0x43,
    F11 = 0x44,
    F12 = 0x45,
};

[[nodiscard]] constexpr std::uint8_t toValue(Keycode keycode) noexcept {
    return static_cast<std::uint8_t>(keycode);
}

}  // namespace hidswitch::core::input
