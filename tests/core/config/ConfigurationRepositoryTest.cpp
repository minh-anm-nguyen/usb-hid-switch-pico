// Covers loading, validating and saving the device's settings.
//
// The device has no screen and no way to ask the user what to do about a
// damaged stored image, so what happens when validation fails is not an edge
// case here — it is most of the behaviour worth testing.

#include <doctest.h>

#include "fakes/FakeConfigurationStore.hpp"

#include "hidswitch/core/config/ConfigurationRepository.hpp"
#include "hidswitch/core/config/DeviceConfiguration.hpp"
#include "hidswitch/core/switching/ScreenLayout.hpp"

#include <cstddef>
#include <cstdint>

namespace {

using namespace hidswitch::core::config;
using hidswitch::core::switching::MouseParkPosition;
using hidswitch::core::switching::OperatingSystem;
using hidswitch::core::switching::ScreenEdge;
using hidswitch::testing::FakeConfigurationStore;

using LoadOutcome = ConfigurationRepository::LoadOutcome;

/// Puts a valid image into `store`, as a previous run of the firmware would.
DeviceConfiguration storeValidImage(FakeConfigurationStore& store,
                                    void (*adjust)(DeviceConfiguration&) = nullptr) {
    ConfigurationRepository writer{store};

    if (adjust != nullptr) {
        adjust(writer.mutableCurrent());
    }

    REQUIRE(writer.save());

    return writer.current();
}

}  // namespace

TEST_SUITE("config.repository") {

TEST_CASE("a blank device starts from defaults") {
    FakeConfigurationStore store;
    ConfigurationRepository repository{store};

    CHECK(repository.load() == LoadOutcome::DefaultsUsedStoreUnreadable);
    CHECK(repository.current().magic == DeviceConfiguration::kMagic);
    CHECK(repository.current().version == DeviceConfiguration::kVersion);
}

TEST_CASE("the defaults describe a usable device") {
    const DeviceConfiguration defaults = defaultConfiguration();

    SUBCASE("the two computers sit on opposite sides of the border") {
        CHECK(defaults.outputs[0].side == static_cast<std::uint8_t>(ScreenEdge::Right));
        CHECK(defaults.outputs[1].side == static_cast<std::uint8_t>(ScreenEdge::Left));
    }

    SUBCASE("each computer has one screen and the pointer is on it") {
        for (const OutputSettings& output : defaults.outputs) {
            CHECK(output.screenCount == 1);
            CHECK(output.activeScreenIndex == 1);
            CHECK(output.borderTop == 0);
            CHECK(output.borderBottom == 32767);
        }
    }

    SUBCASE("switching is immediate and the screensaver is off") {
        CHECK(defaults.edgeJumpThreshold == 0);
        CHECK(defaults.outputs[0].screensaver.mode ==
              static_cast<std::uint8_t>(ScreensaverMode::Disabled));
    }

    SUBCASE("caps lock is the switching key") {
        CHECK(defaults.switchHotkeyKeycode == 0x39);
    }
}

TEST_CASE("settings survive a save and reload") {
    FakeConfigurationStore store;

    const DeviceConfiguration written = storeValidImage(store, [](DeviceConfiguration& settings) {
        settings.outputs[0].horizontalSpeed = 24;
        settings.outputs[0].screenCount = 3;
        settings.outputs[1].operatingSystem = static_cast<std::uint8_t>(OperatingSystem::MacOs);
        settings.edgeJumpThreshold = 500;
        settings.accelerationEnabled = 0;
    });

    ConfigurationRepository repository{store};

    CHECK(repository.load() == LoadOutcome::RestoredFromStore);
    CHECK(repository.current().outputs[0].horizontalSpeed == 24);
    CHECK(repository.current().outputs[0].screenCount == 3);
    CHECK(repository.current().outputs[1].operatingSystem ==
          static_cast<std::uint8_t>(OperatingSystem::MacOs));
    CHECK(repository.current().edgeJumpThreshold == 500);
    CHECK(repository.current().accelerationEnabled == 0);
    CHECK(repository.current().checksum == written.checksum);
}

TEST_CASE("an image from another firmware is refused") {
    // The two store different layouts. Read as ours, such an image would pass
    // its own checksum and yield settings that are complete nonsense.
    FakeConfigurationStore store;
    storeValidImage(store);

    store.flipByte(offsetof(DeviceConfiguration, magic));

    ConfigurationRepository repository{store};

    // Reported as a foreign image rather than as a damaged one: the guards are
    // checked in order, so the outcome names the most specific thing wrong.
    CHECK(repository.load() == LoadOutcome::DefaultsUsedForeignImage);
    CHECK(repository.current().outputs[0].horizontalSpeed == 16);
}

TEST_CASE("an image from another layout version is refused") {
    FakeConfigurationStore store;
    storeValidImage(store);

    // The version sits immediately after the magic value.
    store.flipByte(offsetof(DeviceConfiguration, version));

    ConfigurationRepository repository{store};

    CHECK(repository.load() == LoadOutcome::DefaultsUsedVersionMismatch);
}

TEST_CASE("a damaged image is refused rather than half applied") {
    FakeConfigurationStore store;
    storeValidImage(store, [](DeviceConfiguration& settings) {
        settings.outputs[0].horizontalSpeed = 99;
    });

    store.flipByte(offsetof(DeviceConfiguration, outputs));

    ConfigurationRepository repository{store};

    CHECK(repository.load() == LoadOutcome::DefaultsUsedChecksumMismatch);
    CHECK(repository.current().outputs[0].horizontalSpeed == 16);
}

TEST_CASE("the checksum covers every field") {
    // Damaging any byte before the checksum must be caught. Anything the
    // checksum did not cover could be corrupted silently.
    for (std::size_t offset = 0; offset < kChecksummedConfigurationBytes; offset += 7) {
        FakeConfigurationStore store;
        storeValidImage(store);
        store.flipByte(offset);

        ConfigurationRepository repository{store};

        CHECK(repository.load() != LoadOutcome::RestoredFromStore);
    }
}

TEST_CASE("a store that cannot be read falls back to defaults") {
    FakeConfigurationStore store;
    storeValidImage(store);
    store.isReadable = false;

    ConfigurationRepository repository{store};

    CHECK(repository.load() == LoadOutcome::DefaultsUsedStoreUnreadable);
    CHECK(repository.lastLoadOutcome() == LoadOutcome::DefaultsUsedStoreUnreadable);
}

TEST_CASE("a store that cannot be written reports the failure") {
    FakeConfigurationStore store;
    store.isWritable = false;

    ConfigurationRepository repository{store};

    CHECK_FALSE(repository.save());
    CHECK(store.writeCount == 1);
}

TEST_CASE("saving stamps the magic and version whatever the caller left there") {
    // So that no caller can produce an image whose guards disagree with its
    // contents.
    FakeConfigurationStore store;
    ConfigurationRepository repository{store};

    repository.mutableCurrent().magic = 0;
    repository.mutableCurrent().version = 999;

    REQUIRE(repository.save());

    CHECK(repository.current().magic == DeviceConfiguration::kMagic);
    CHECK(repository.current().version == DeviceConfiguration::kVersion);

    ConfigurationRepository reader{store};
    CHECK(reader.load() == LoadOutcome::RestoredFromStore);
}

TEST_CASE("wiping erases the store and returns to defaults") {
    FakeConfigurationStore store;
    storeValidImage(store, [](DeviceConfiguration& settings) {
        settings.outputs[0].horizontalSpeed = 42;
    });

    ConfigurationRepository repository{store};
    REQUIRE(repository.load() == LoadOutcome::RestoredFromStore);

    CHECK(repository.wipe());
    CHECK(store.eraseCount == 1);
    CHECK(repository.current().outputs[0].horizontalSpeed == 16);

    CHECK(repository.load() == LoadOutcome::DefaultsUsedStoreUnreadable);
}

TEST_CASE("a failed erase still returns the settings to defaults") {
    // The user asked to start again. Leaving the old settings in place while
    // reporting a failure would be the more surprising outcome, and the next
    // save overwrites whatever survived.
    FakeConfigurationStore store;
    storeValidImage(store, [](DeviceConfiguration& settings) {
        settings.outputs[0].verticalSpeed = 7;
    });

    ConfigurationRepository repository{store};
    REQUIRE(repository.load() == LoadOutcome::RestoredFromStore);

    store.isErasable = false;

    CHECK_FALSE(repository.wipe());
    CHECK(repository.current().outputs[0].verticalSpeed == 28);
}

TEST_CASE("loading twice is safe") {
    FakeConfigurationStore store;
    storeValidImage(store, [](DeviceConfiguration& settings) {
        settings.outputs[1].screenCount = 4;
    });

    ConfigurationRepository repository{store};

    CHECK(repository.load() == LoadOutcome::RestoredFromStore);
    CHECK(repository.load() == LoadOutcome::RestoredFromStore);
    CHECK(repository.current().outputs[1].screenCount == 4);
}

TEST_CASE("output settings convert to the layout the switching logic needs") {
    OutputSettings settings;
    settings.side = static_cast<std::uint8_t>(ScreenEdge::Left);
    settings.screenCount = 3;
    settings.activeScreenIndex = 2;
    settings.operatingSystem = static_cast<std::uint8_t>(OperatingSystem::Windows);
    settings.borderTop = 1000;
    settings.borderBottom = 30000;
    settings.parkPosition = static_cast<std::uint8_t>(MouseParkPosition::Top);

    const auto layout = toScreenLayout(settings);

    CHECK(layout.side == ScreenEdge::Left);
    CHECK(layout.screenCount == 3);
    CHECK(layout.activeScreenIndex == 2);
    CHECK(layout.operatingSystem == OperatingSystem::Windows);
    CHECK(layout.border.top == 1000);
    CHECK(layout.border.bottom == 30000);
    CHECK(layout.parkPosition == MouseParkPosition::Top);
}

TEST_CASE("a stored zero screen count is read as one screen") {
    // Zero would mean a computer with no screens, which cannot be switched to
    // and would make the switching arithmetic behave strangely.
    OutputSettings settings;
    settings.screenCount = 0;
    settings.activeScreenIndex = 0;

    const auto layout = toScreenLayout(settings);

    CHECK(layout.screenCount == 1);
    CHECK(layout.activeScreenIndex == 1);
}

TEST_CASE("the stored layout has no holes in it") {
    // Bytes the compiler inserted would make the checksum depend on whatever
    // happened to be in memory, and the image would fail to validate at random.
    CHECK(sizeof(ScreensaverSettings) == 24);
    CHECK(sizeof(OutputSettings) == 56);
    CHECK(sizeof(DeviceConfiguration) == 136);
    CHECK(kChecksummedConfigurationBytes == 132);
}

}  // TEST_SUITE("config.repository")
