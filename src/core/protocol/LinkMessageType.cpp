#include "hidswitch/core/protocol/LinkMessageType.hpp"

namespace hidswitch::core::protocol {

std::string_view describe(LinkMessageType type) noexcept {
    switch (type) {
        case LinkMessageType::None:
            return "none";
        case LinkMessageType::KeyboardReport:
            return "keyboard-report";
        case LinkMessageType::MouseReport:
            return "mouse-report";
        case LinkMessageType::ConsumerControl:
            return "consumer-control";
        case LinkMessageType::SystemControl:
            return "system-control";
        case LinkMessageType::SelectOutput:
            return "select-output";
        case LinkMessageType::MouseZoom:
            return "mouse-zoom";
        case LinkMessageType::KeyboardLedState:
            return "keyboard-led-state";
        case LinkMessageType::SwitchLock:
            return "switch-lock";
        case LinkMessageType::SyncScreenBorders:
            return "sync-screen-borders";
        case LinkMessageType::FlashStatusLed:
            return "flash-status-led";
        case LinkMessageType::Screensaver:
            return "screensaver";
        case LinkMessageType::Heartbeat:
            return "heartbeat";
        case LinkMessageType::GamingMode:
            return "gaming-mode";
        case LinkMessageType::WipeConfiguration:
            return "wipe-configuration";
        case LinkMessageType::SaveConfiguration:
            return "save-configuration";
        case LinkMessageType::Reboot:
            return "reboot";
        case LinkMessageType::GetConfigurationValue:
            return "get-configuration-value";
        case LinkMessageType::SetConfigurationValue:
            return "set-configuration-value";
        case LinkMessageType::GetAllConfigurationValues:
            return "get-all-configuration-values";
        case LinkMessageType::ProxyToPeer:
            return "proxy-to-peer";
        case LinkMessageType::EnterFirmwareUpgrade:
            return "enter-firmware-upgrade";
        case LinkMessageType::RequestFirmwareBytes:
            return "request-firmware-bytes";
        case LinkMessageType::FirmwareBytesResponse:
            return "firmware-bytes-response";
    }

    // Reached only for a code this firmware has no name for, which means the
    // peer is speaking a protocol revision this build predates.
    return "unrecognised";
}

}  // namespace hidswitch::core::protocol
