#pragma once

#include "hidswitch/core/config/DeviceConfiguration.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>

namespace hidswitch::core::config {

/// Where the configuration is kept between power cycles.
///
/// Declared here rather than in a general storage interface, and kept to the
/// three operations the repository actually performs. A narrow interface is
/// trivial to stand in for — the tests below drive the whole repository through
/// a few dozen lines of fake — and it says exactly what the repository needs
/// from the hardware, which is much less than the hardware can do.
class IConfigurationStore {
public:
    IConfigurationStore() = default;
    IConfigurationStore(const IConfigurationStore&) = delete;
    IConfigurationStore& operator=(const IConfigurationStore&) = delete;

    virtual ~IConfigurationStore() = default;

    /// Fills `destination` with the stored image. Returns false when there is
    /// nothing readable there.
    [[nodiscard]] virtual bool read(util::Span<std::byte> destination) const = 0;

    /// Replaces the stored image with `source`.
    [[nodiscard]] virtual bool write(util::Span<const std::byte> source) = 0;

    /// Discards the stored image, so the next read finds nothing valid.
    [[nodiscard]] virtual bool erase() = 0;

protected:
    IConfigurationStore(IConfigurationStore&&) = default;
    IConfigurationStore& operator=(IConfigurationStore&&) = default;
};

/// Loads, validates and saves the device's configuration.
///
/// Everything about persistence lives here, so that the rest of the firmware
/// reads settings from a plain structure and never has to think about flash,
/// checksums or what happens when the stored image is damaged.
///
/// A stored image is used only when all three of its guards agree: the magic
/// value marks it as belonging to this firmware, the version matches this
/// build's layout, and the checksum matches its contents. Any one of them
/// failing means falling back to defaults — which is the right answer for a
/// device with no screen and no way to ask the user what to do. Half-applying a
/// damaged image would leave settings that look plausible and behave wrongly.
class ConfigurationRepository {
public:
    /// Where the settings now in use came from.
    enum class LoadOutcome : std::uint8_t {
        /// The stored image was valid and is now in use.
        RestoredFromStore,

        /// Nothing could be read at all — a blank device, or a store that
        /// reported a failure.
        DefaultsUsedStoreUnreadable,

        /// What was read does not belong to this firmware.
        DefaultsUsedForeignImage,

        /// It belongs to this firmware but to a different layout.
        DefaultsUsedVersionMismatch,

        /// It is the right shape but its contents are damaged.
        DefaultsUsedChecksumMismatch,
    };

    explicit ConfigurationRepository(IConfigurationStore& store) noexcept;

    /// Reads the stored settings, or falls back to defaults. Safe to call
    /// again; the result always leaves a usable configuration in place.
    LoadOutcome load() noexcept;

    /// Writes the current settings, recomputing the checksum first.
    [[nodiscard]] bool save() noexcept;

    /// Discards the stored settings and returns to defaults.
    ///
    /// The in-memory settings are reset whether or not the erase succeeded: the
    /// user asked to start again, and leaving the old settings in place while
    /// reporting failure would be the more surprising outcome.
    [[nodiscard]] bool wipe() noexcept;

    [[nodiscard]] const DeviceConfiguration& current() const noexcept { return configuration_; }

    /// The settings, for modification. Changes stay in memory until save().
    [[nodiscard]] DeviceConfiguration& mutableCurrent() noexcept { return configuration_; }

    /// The outcome of the most recent load, for diagnostics.
    [[nodiscard]] LoadOutcome lastLoadOutcome() const noexcept { return lastLoadOutcome_; }

    /// The checksum an image with these contents should carry.
    [[nodiscard]] static std::uint32_t checksumOf(const DeviceConfiguration& configuration) noexcept;

private:
    IConfigurationStore& store_;
    DeviceConfiguration configuration_;
    LoadOutcome lastLoadOutcome_ = LoadOutcome::DefaultsUsedStoreUnreadable;
};

}  // namespace hidswitch::core::config
