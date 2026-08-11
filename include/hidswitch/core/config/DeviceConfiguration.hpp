#pragma once

#include "hidswitch/core/switching/ScreenLayout.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace hidswitch::core::config {

/// What the pointer does on a computer that has been left idle.
///
/// Not a screensaver in the original sense — it exists to stop one, or to keep
/// a session from locking, on the computer nobody is currently using. The
/// values are stored in flash and must not change.
enum class ScreensaverMode : std::uint8_t {
    Disabled = 0,

    /// The pointer travels across the screen and bounces off the edges.
    Bouncing = 1,

    /// The pointer twitches by a pixel or two every few seconds. Less
    /// distracting, and enough to register as activity.
    Twitching = 2,
};

/// Screensaver settings for one computer.
struct ScreensaverSettings {
    /// How long the computer must go untouched before the pointer starts
    /// moving.
    std::uint64_t idleBeforeStartMicroseconds = 0;

    /// How long the movement continues before stopping. Zero means it never
    /// stops, which is what keeps a session alive indefinitely; a finite value
    /// lets the screen lock once the user has genuinely gone away.
    std::uint64_t maximumRuntimeMicroseconds = 0;

    std::uint8_t mode = static_cast<std::uint8_t>(ScreensaverMode::Disabled);

    /// True to move the pointer only while this computer is *not* the one being
    /// used, which is almost always what is wanted.
    std::uint8_t onlyWhenInactive = 0;

    /// Padding, present so that the structure has a layout with no holes in it.
    /// The stored image is checksummed byte by byte, and bytes the compiler
    /// inserted would make that checksum depend on whatever happened to be in
    /// memory.
    std::array<std::uint8_t, 6> reserved{};
};

static_assert(sizeof(ScreensaverSettings) == 24, "the stored layout must have no implicit padding");

/// Everything configurable about one of the two computers.
struct OutputSettings {
    ScreensaverSettings screensaver;

    /// How many virtual desktops or monitors this computer has.
    std::uint32_t screenCount = 1;

    /// Which of them the pointer is on, counting from one at the border. Saved
    /// so the device comes back where it left off after a reboot.
    std::uint32_t activeScreenIndex = 1;

    /// Pointer speed, per axis. Two monitors rarely have the same shape, and a
    /// wider screen needs a larger horizontal speed to feel the same.
    std::int32_t horizontalSpeed = 16;
    std::int32_t verticalSpeed = 28;

    /// The calibrated vertical band this screen occupies, used to keep the
    /// pointer at the same height when crossing to a screen of another size.
    std::int32_t borderTop = 0;
    std::int32_t borderBottom = 32767;

    std::uint8_t operatingSystem = static_cast<std::uint8_t>(switching::OperatingSystem::Linux);

    /// Which side of the pair this computer's screens sit on.
    std::uint8_t side = static_cast<std::uint8_t>(switching::ScreenEdge::Right);

    /// Where the pointer is left when control moves away from this computer.
    std::uint8_t parkPosition =
        static_cast<std::uint8_t>(switching::MouseParkPosition::Previous);

    std::array<std::uint8_t, 5> reserved{};
};

static_assert(sizeof(OutputSettings) == 56, "the stored layout must have no implicit padding");

/// The whole of the device's persistent configuration.
///
/// The layout is the stored format. Every field is sized and ordered so that
/// the structure has no implicit padding, which the assertions below enforce:
/// the image is checksummed as raw bytes, and padding the compiler inserted
/// would make the checksum depend on uninitialised memory and fail at random.
///
/// The checksum is the last member, and covers everything before it.
struct DeviceConfiguration {
    /// Computers this device switches between.
    static constexpr std::size_t kOutputCount = 2;

    /// Marks the stored image as belonging to this firmware.
    ///
    /// Deliberately different from the value the firmware this project
    /// reimplements uses. The two store different layouts, and a stored image
    /// from one read as the other would pass its checksum and yield settings
    /// that are complete nonsense. Rejecting it and starting from defaults is
    /// the only safe reading.
    static constexpr std::uint32_t kMagic = 0x53574831;

    /// Bumped whenever the layout changes. A mismatch means the stored image
    /// describes something this build does not understand, and defaults are
    /// used instead.
    static constexpr std::uint32_t kVersion = 1;

    std::array<OutputSettings, kOutputCount> outputs{};

    std::uint32_t magic = kMagic;
    std::uint32_t version = kVersion;

    /// How far past the edge the pointer must be pushed before control changes
    /// hands. Zero switches as soon as the edge is reached; a few hundred means
    /// the user has to push deliberately.
    std::uint16_t edgeJumpThreshold = 0;

    /// Force an attached mouse into the boot protocol. Simpler and more
    /// uniform, at the cost of extra buttons and high-resolution scrolling.
    std::uint8_t forceMouseBootProtocol = 0;

    /// The same for an attached keyboard.
    std::uint8_t forceKeyboardBootProtocol = 0;

    /// Use the caps lock light to show which computer is selected, giving up
    /// its original meaning.
    std::uint8_t useCapsLockAsOutputIndicator = 0;

    /// The key that switches computers, as a HID keycode.
    std::uint8_t switchHotkeyKeycode = 0x39;

    std::uint8_t accelerationEnabled = 1;

    /// Require the keyboard on one board and the mouse on the other. Fixes
    /// devices that misbehave when both share a port.
    std::uint8_t enforceDevicePorts = 0;

    std::uint32_t reserved = 0;

    /// Covers every byte before it. Must stay last.
    std::uint32_t checksum = 0;
};

static_assert(sizeof(DeviceConfiguration) == 136, "the stored layout must have no implicit padding");
static_assert(std::is_trivially_copyable_v<DeviceConfiguration>,
              "the configuration is written to flash as raw bytes");

/// Bytes covered by the checksum: everything except the checksum itself.
inline constexpr std::size_t kChecksummedConfigurationBytes =
    sizeof(DeviceConfiguration) - sizeof(std::uint32_t);

/// The settings a device starts from, and returns to when the stored image is
/// missing or unusable.
[[nodiscard]] DeviceConfiguration defaultConfiguration() noexcept;

/// The layout of one computer's screens, as the switching logic needs it.
[[nodiscard]] switching::ScreenLayout toScreenLayout(const OutputSettings& settings) noexcept;

}  // namespace hidswitch::core::config
