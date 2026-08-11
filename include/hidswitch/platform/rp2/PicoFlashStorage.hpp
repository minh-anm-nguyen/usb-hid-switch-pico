#pragma once

#include "hidswitch/core/config/ConfigurationRepository.hpp"
#include "hidswitch/core/firmware/FirmwareUpdateCoordinator.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>

namespace hidswitch::platform::rp2 {

/// Where things live in flash, as the linker script laid them out.
///
/// Read from symbols the script defines rather than written out here as
/// addresses, so that moving a region means editing one file and not two.
namespace flashLayout {

/// The whole image a firmware transfer copies, including its metadata.
inline constexpr std::uint32_t kImageSize = 256 * 1024;

/// Bytes programmed in one go. The part cannot write less.
inline constexpr std::uint32_t kPageSize = 256;

/// Bytes erased in one go. The part cannot erase less, so writing anywhere in a
/// sector means rewriting the whole sector.
inline constexpr std::uint32_t kSectorSize = 4096;

[[nodiscard]] const std::uint8_t* imageStart() noexcept;
[[nodiscard]] const std::uint8_t* settingsStart() noexcept;
[[nodiscard]] const std::uint8_t* diskImageStart() noexcept;

}  // namespace flashLayout

/// Keeps the settings in the sector at the very end of flash.
///
/// As far from the image as the part allows, so that writing one cannot disturb
/// the other and so that settings survive a firmware update untouched.
class PicoSettingsStore final : public core::config::IConfigurationStore {
public:
    [[nodiscard]] bool read(util::Span<std::byte> destination) const override;

    [[nodiscard]] bool write(util::Span<const std::byte> source) override;

    [[nodiscard]] bool erase() override;
};

/// Reads and writes the firmware image itself.
///
/// Writing here overwrites the running program, which is only survivable
/// because the whole thing was copied into RAM at start-up — the linker script
/// arranges that, and it is not an optimisation but the precondition for this
/// class existing at all. Code executing from flash cannot survive that flash
/// being erased underneath it.
class PicoFirmwareImageStore final : public core::firmware::IFirmwareImageStore {
public:
    [[nodiscard]] std::uint32_t imageSize() const noexcept override;

    [[nodiscard]] std::uint32_t readWord(std::uint32_t address) const noexcept override;

    [[nodiscard]] bool writePage(std::uint32_t address,
                                 util::Span<const std::byte> page) noexcept override;

    [[nodiscard]] std::uint32_t checksumOfStoredImage() const noexcept override;

    [[nodiscard]] bool invalidate() noexcept override;
};

}  // namespace hidswitch::platform::rp2
