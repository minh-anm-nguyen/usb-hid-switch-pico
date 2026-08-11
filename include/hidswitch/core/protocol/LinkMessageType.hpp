#pragma once

#include <cstdint>
#include <string_view>

namespace hidswitch::core::protocol {

/// What a packet on the board-to-board serial link means.
///
/// The numeric values are part of the wire format and are fixed: a board
/// running this firmware has to interoperate with a board running the original,
/// and the two exchange these codes directly. The gaps at 0, 16 and 17 are
/// deliberate — 0 is reserved so that a run of zero bytes can never decode as a
/// valid message, and 16 and 17 belonged to messages that no longer exist.
/// Reusing either would make an old board misread a new one.
enum class LinkMessageType : std::uint8_t {
    /// Not a message. Reserved so that blank input never looks meaningful.
    None = 0,

    // Input forwarded to whichever board is driving the selected computer.
    KeyboardReport = 1,
    MouseReport    = 2,
    ConsumerControl = 14,
    SystemControl   = 15,

    // Switching and the state that has to stay identical on both boards.
    SelectOutput      = 3,
    MouseZoom         = 5,
    KeyboardLedState  = 6,
    SwitchLock        = 7,
    SyncScreenBorders = 8,
    FlashStatusLed    = 9,
    Screensaver       = 11,
    Heartbeat         = 12,
    GamingMode        = 13,

    // Configuration, reachable both from the peer board and from the host over
    // the vendor interface.
    WipeConfiguration         = 10,
    SaveConfiguration         = 18,
    Reboot                    = 19,
    GetConfigurationValue     = 20,
    SetConfigurationValue     = 21,
    GetAllConfigurationValues = 22,

    /// Carries another message for the peer, so that a host attached to one
    /// board can address the other one through it.
    ProxyToPeer = 23,

    // Copying a firmware image from the board that has the newer one.
    EnterFirmwareUpgrade  = 4,
    RequestFirmwareBytes  = 24,
    FirmwareBytesResponse = 25,
};

/// A short name for a message type, for diagnostics and test failure output.
/// Unknown values are reported as such rather than being formatted as a number,
/// since a value arriving here that is not listed above indicates a peer
/// speaking a protocol this firmware does not know.
[[nodiscard]] std::string_view describe(LinkMessageType type) noexcept;

}  // namespace hidswitch::core::protocol
