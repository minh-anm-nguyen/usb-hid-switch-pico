#include "hidswitch/core/config/DeviceConfiguration.hpp"

#include "hidswitch/core/input/Keycode.hpp"

namespace hidswitch::core::config {

namespace {

using switching::MouseParkPosition;
using switching::OperatingSystem;
using switching::ScreenEdge;

/// The two computers are laid out with the first on the right of the border and
/// the second on the left, matching the picture the switching logic works from.
constexpr std::size_t kFirstOutput = 0;
constexpr std::size_t kSecondOutput = 1;

/// A sensible starting speed for a screen of roughly sixteen by nine. The
/// vertical figure is larger because the coordinate grid is square while the
/// screen is not, so the same physical movement covers more grid vertically.
constexpr std::int32_t kDefaultHorizontalSpeed = 16;
constexpr std::int32_t kDefaultVerticalSpeed = 28;

}  // namespace

DeviceConfiguration defaultConfiguration() noexcept {
    DeviceConfiguration configuration;

    for (OutputSettings& output : configuration.outputs) {
        output.screenCount = 1;
        output.activeScreenIndex = 1;
        output.horizontalSpeed = kDefaultHorizontalSpeed;
        output.verticalSpeed = kDefaultVerticalSpeed;
        output.borderTop = input::kMinimumScreenCoordinate;
        output.borderBottom = input::kMaximumScreenCoordinate;
        output.operatingSystem = static_cast<std::uint8_t>(OperatingSystem::Linux);
        output.parkPosition = static_cast<std::uint8_t>(MouseParkPosition::Previous);
        output.screensaver = ScreensaverSettings{};
    }

    configuration.outputs[kFirstOutput].side = static_cast<std::uint8_t>(ScreenEdge::Right);
    configuration.outputs[kSecondOutput].side = static_cast<std::uint8_t>(ScreenEdge::Left);

    configuration.magic = DeviceConfiguration::kMagic;
    configuration.version = DeviceConfiguration::kVersion;

    // Switching as soon as the edge is reached. A threshold is something to
    // turn on once the device is in daily use and the pointer is found to slip
    // across while aiming at something near the edge.
    configuration.edgeJumpThreshold = 0;

    configuration.forceMouseBootProtocol = 0;
    configuration.forceKeyboardBootProtocol = 0;
    configuration.useCapsLockAsOutputIndicator = 0;
    configuration.switchHotkeyKeycode = input::toValue(input::Keycode::CapsLock);
    configuration.accelerationEnabled = 1;
    configuration.enforceDevicePorts = 0;
    configuration.reserved = 0;
    configuration.checksum = 0;

    return configuration;
}

switching::ScreenLayout toScreenLayout(const OutputSettings& settings) noexcept {
    switching::ScreenLayout layout;

    layout.side = static_cast<ScreenEdge>(settings.side);
    layout.screenCount = settings.screenCount == 0 ? 1 : settings.screenCount;
    layout.activeScreenIndex = settings.activeScreenIndex == 0 ? 1 : settings.activeScreenIndex;
    layout.operatingSystem = static_cast<OperatingSystem>(settings.operatingSystem);
    layout.border.top = settings.borderTop;
    layout.border.bottom = settings.borderBottom;
    layout.parkPosition = static_cast<MouseParkPosition>(settings.parkPosition);

    return layout;
}

}  // namespace hidswitch::core::config
