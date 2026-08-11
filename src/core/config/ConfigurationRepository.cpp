#include "hidswitch/core/config/ConfigurationRepository.hpp"

#include "hidswitch/core/protocol/Checksum.hpp"

#include <cstring>

namespace hidswitch::core::config {

ConfigurationRepository::ConfigurationRepository(IConfigurationStore& store) noexcept
    : store_(store), configuration_(defaultConfiguration()) {}

std::uint32_t ConfigurationRepository::checksumOf(const DeviceConfiguration& configuration) noexcept {
    // Covers every byte except the checksum field itself, which is why that
    // field is last. The structure is asserted to have no implicit padding, so
    // the bytes summed here are all meaningful and the result is reproducible.
    const auto* bytes = reinterpret_cast<const std::byte*>(&configuration);

    return protocol::crc32(util::Span<const std::byte>(bytes, kChecksummedConfigurationBytes));
}

ConfigurationRepository::LoadOutcome ConfigurationRepository::load() noexcept {
    DeviceConfiguration stored{};
    auto* destination = reinterpret_cast<std::byte*>(&stored);

    const auto fallBackToDefaults = [this](LoadOutcome outcome) {
        configuration_ = defaultConfiguration();
        lastLoadOutcome_ = outcome;
        return outcome;
    };

    if (!store_.read(util::Span<std::byte>(destination, sizeof(DeviceConfiguration)))) {
        return fallBackToDefaults(LoadOutcome::DefaultsUsedStoreUnreadable);
    }

    // The three guards are checked in order of how much they tell us, so that
    // the reported outcome names the most specific thing that was wrong.
    if (stored.magic != DeviceConfiguration::kMagic) {
        return fallBackToDefaults(LoadOutcome::DefaultsUsedForeignImage);
    }

    if (stored.version != DeviceConfiguration::kVersion) {
        return fallBackToDefaults(LoadOutcome::DefaultsUsedVersionMismatch);
    }

    if (stored.checksum != checksumOf(stored)) {
        return fallBackToDefaults(LoadOutcome::DefaultsUsedChecksumMismatch);
    }

    configuration_ = stored;
    lastLoadOutcome_ = LoadOutcome::RestoredFromStore;

    return lastLoadOutcome_;
}

bool ConfigurationRepository::save() noexcept {
    // Stamped on every save rather than trusted from whatever set the fields,
    // so that no caller can produce an image whose checksum does not match.
    configuration_.magic = DeviceConfiguration::kMagic;
    configuration_.version = DeviceConfiguration::kVersion;
    configuration_.checksum = checksumOf(configuration_);

    const auto* bytes = reinterpret_cast<const std::byte*>(&configuration_);

    return store_.write(util::Span<const std::byte>(bytes, sizeof(DeviceConfiguration)));
}

bool ConfigurationRepository::wipe() noexcept {
    const bool erased = store_.erase();

    // Reset regardless of whether the erase reported success. The user asked to
    // start again; leaving the old settings in place while reporting a failure
    // would be the more surprising outcome, and the next save will overwrite
    // whatever survived anyway.
    configuration_ = defaultConfiguration();
    lastLoadOutcome_ = LoadOutcome::DefaultsUsedStoreUnreadable;

    return erased;
}

}  // namespace hidswitch::core::config
