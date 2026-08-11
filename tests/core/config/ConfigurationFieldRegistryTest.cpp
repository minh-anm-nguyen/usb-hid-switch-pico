// Covers reaching individual settings by protocol index.
//
// This is the surface a configuration page talks to, so what matters is that
// each index still addresses the value it always did, that types and lengths
// are reported correctly, and that read-only values cannot be written.

#include <doctest.h>

#include "hidswitch/core/config/ConfigurationFieldRegistry.hpp"
#include "hidswitch/core/config/DeviceConfiguration.hpp"
#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace {

using namespace hidswitch::core::config;
using hidswitch::util::Span;

/// A configuration and status pair, as the runtime would hold.
struct AccessFixture {
    DeviceConfiguration configuration = defaultConfiguration();
    RuntimeStatus status;

    [[nodiscard]] ConfigurationAccess access() { return ConfigurationAccess{configuration, status}; }
};

/// Reads a field by index into a buffer, returning the bytes produced.
std::size_t readField(AccessFixture& fixture, std::uint8_t index,
                      std::array<std::byte, 8>& destination) {
    const auto field = ConfigurationFieldRegistry::findByIndex(index);
    REQUIRE(field.has_value());

    const ConfigurationAccess access = fixture.access();
    return field->read(access, Span<std::byte>(destination));
}

/// Writes a little-endian value to a field by index.
bool writeField(AccessFixture& fixture, std::uint8_t index, std::uint64_t value) {
    const auto field = ConfigurationFieldRegistry::findByIndex(index);
    REQUIRE(field.has_value());

    std::array<std::byte, 8> encoded{};
    for (std::size_t position = 0; position < encoded.size(); ++position) {
        encoded[position] = static_cast<std::byte>((value >> (8U * position)) & 0xFFU);
    }

    ConfigurationAccess access = fixture.access();
    return field->write(access, Span<const std::byte>(encoded));
}

}  // namespace

TEST_SUITE("config.field-registry") {

TEST_CASE("a setting is written and read back by index") {
    AccessFixture fixture;

    CHECK(writeField(fixture, 12, 24));

    CHECK(fixture.configuration.outputs[0].horizontalSpeed == 24);

    std::array<std::byte, 8> buffer{};
    CHECK(readField(fixture, 12, buffer) == 4);
    CHECK(static_cast<unsigned>(buffer[0]) == 24);
}

TEST_CASE("the two computers have separate fields at separate indices") {
    AccessFixture fixture;

    CHECK(writeField(fixture, 13, 40));
    CHECK(writeField(fixture, 43, 90));

    CHECK(fixture.configuration.outputs[0].verticalSpeed == 40);
    CHECK(fixture.configuration.outputs[1].verticalSpeed == 90);
}

TEST_CASE("a field nested inside a computer's settings is reachable") {
    AccessFixture fixture;

    CHECK(writeField(fixture, 19, static_cast<std::uint64_t>(ScreensaverMode::Bouncing)));
    CHECK(writeField(fixture, 51, 240'000'000));

    CHECK(fixture.configuration.outputs[0].screensaver.mode ==
          static_cast<std::uint8_t>(ScreensaverMode::Bouncing));
    CHECK(fixture.configuration.outputs[1].screensaver.idleBeforeStartMicroseconds == 240'000'000);
}

TEST_CASE("a negative setting survives the round trip") {
    // Speeds and borders are signed, and a value that came back unsigned would
    // send the pointer the wrong way.
    AccessFixture fixture;
    const auto field = ConfigurationFieldRegistry::findByIndex(14);
    REQUIRE(field.has_value());

    std::array<std::byte, 8> encoded{};
    const auto negative = static_cast<std::uint32_t>(-500);
    for (std::size_t position = 0; position < 4; ++position) {
        encoded[position] = static_cast<std::byte>((negative >> (8U * position)) & 0xFFU);
    }

    ConfigurationAccess access = fixture.access();
    CHECK(field->write(access, Span<const std::byte>(encoded)));
    CHECK(fixture.configuration.outputs[0].borderTop == -500);
}

TEST_CASE("each field reports the type and length of what it addresses") {
    // The configuration page reads these to decide how to render and validate
    // each control, and the sizes come from the member declarations rather than
    // from the table, so they cannot disagree.
    const auto speed = ConfigurationFieldRegistry::findByIndex(12);
    const auto operatingSystem = ConfigurationFieldRegistry::findByIndex(16);
    const auto threshold = ConfigurationFieldRegistry::findByIndex(77);

    REQUIRE(speed.has_value());
    CHECK(speed->type() == ValueType::Int32);
    CHECK(speed->byteLength() == 4);

    REQUIRE(operatingSystem.has_value());
    CHECK(operatingSystem->type() == ValueType::UInt8);
    CHECK(operatingSystem->byteLength() == 1);

    REQUIRE(threshold.has_value());
    CHECK(threshold->type() == ValueType::UInt16);
    CHECK(threshold->byteLength() == 2);
}

TEST_CASE("a value wider than the payload is truncated to what fits") {
    // A packet payload is eight bytes and the first carries the index, leaving
    // seven — which still spans more than two million years of microseconds.
    const auto idleTime = ConfigurationFieldRegistry::findByIndex(21);

    REQUIRE(idleTime.has_value());
    CHECK(idleTime->type() == ValueType::UInt64);
    CHECK(idleTime->byteLength() == 7);
}

TEST_CASE("read-only values report what the device is doing") {
    AccessFixture fixture;
    fixture.status.activeOutput = 1;
    fixture.status.pointerX = -1234;
    fixture.status.firmwareVersion = 0x0102;

    std::array<std::byte, 8> buffer{};

    CHECK(readField(fixture, 0, buffer) == 1);
    CHECK(static_cast<unsigned>(buffer[0]) == 1);

    CHECK(readField(fixture, 78, buffer) == 2);
    CHECK(static_cast<unsigned>(buffer[0]) == 0x02);
    CHECK(static_cast<unsigned>(buffer[1]) == 0x01);
}

TEST_CASE("a read-only value cannot be written") {
    // Writing to one would mean nothing: it describes what the device is doing
    // rather than how it is configured.
    AccessFixture fixture;
    fixture.status.activeOutput = 0;

    CHECK_FALSE(writeField(fixture, 0, 1));
    CHECK(fixture.status.activeOutput == 0);

    CHECK_FALSE(writeField(fixture, 79, 0xDEADBEEF));
    CHECK(fixture.status.firmwareChecksum == 0);
}

TEST_CASE("read-only fields say so") {
    CHECK(ConfigurationFieldRegistry::findByIndex(0)->isReadOnly());
    CHECK(ConfigurationFieldRegistry::findByIndex(80)->isReadOnly());
    CHECK_FALSE(ConfigurationFieldRegistry::findByIndex(12)->isReadOnly());
}

TEST_CASE("an index nothing is registered for is reported as absent") {
    CHECK_FALSE(ConfigurationFieldRegistry::findByIndex(200).has_value());
    CHECK_FALSE(ConfigurationFieldRegistry::findByIndex(99).has_value());
}

TEST_CASE("a short source leaves the setting untouched") {
    AccessFixture fixture;
    fixture.configuration.outputs[0].horizontalSpeed = 16;

    const auto field = ConfigurationFieldRegistry::findByIndex(12);
    REQUIRE(field.has_value());

    std::array<std::byte, 2> tooShort{std::byte{9}, std::byte{0}};
    ConfigurationAccess access = fixture.access();

    CHECK_FALSE(field->write(access, Span<const std::byte>(tooShort)));
    CHECK(fixture.configuration.outputs[0].horizontalSpeed == 16);
}

TEST_CASE("a short destination produces nothing rather than a partial value") {
    AccessFixture fixture;
    const auto field = ConfigurationFieldRegistry::findByIndex(12);
    REQUIRE(field.has_value());

    std::array<std::byte, 2> tooShort{};
    const ConfigurationAccess access = fixture.access();

    CHECK(field->read(access, Span<std::byte>(tooShort)) == 0);
}

TEST_CASE("the whole table can be walked, as the configuration page does") {
    // The page opens by asking for everything at once, so it has to be able to
    // enumerate the fields rather than knowing the indices in advance.
    AccessFixture fixture;
    std::size_t visited = 0;

    for (std::size_t position = 0; position < ConfigurationFieldRegistry::size(); ++position) {
        const auto field = ConfigurationFieldRegistry::at(position);
        REQUIRE(field.has_value());
        CHECK(field->isUsable());
        CHECK_FALSE(field->name().empty());

        std::array<std::byte, 8> buffer{};
        const ConfigurationAccess access = fixture.access();
        CHECK(field->read(access, Span<std::byte>(buffer)) == field->byteLength());

        ++visited;
    }

    CHECK(visited == ConfigurationFieldRegistry::size());
    CHECK_FALSE(ConfigurationFieldRegistry::at(ConfigurationFieldRegistry::size()).has_value());
}

TEST_CASE("every registered index is unique") {
    // Two fields sharing an index would make one of them unreachable, and which
    // one would depend on table order.
    for (std::size_t left = 0; left < ConfigurationFieldRegistry::size(); ++left) {
        for (std::size_t right = left + 1; right < ConfigurationFieldRegistry::size(); ++right) {
            CHECK(ConfigurationFieldRegistry::at(left)->index() !=
                  ConfigurationFieldRegistry::at(right)->index());
        }
    }
}

TEST_CASE("looking a field up by index finds the same one the table holds") {
    for (std::size_t position = 0; position < ConfigurationFieldRegistry::size(); ++position) {
        const auto byPosition = ConfigurationFieldRegistry::at(position);
        const auto byIndex = ConfigurationFieldRegistry::findByIndex(byPosition->index());

        REQUIRE(byIndex.has_value());
        CHECK(byIndex->name() == byPosition->name());
    }
}

TEST_CASE("an unusable field reads nothing rather than misbehaving") {
    AccessFixture fixture;
    const ConfigurationField empty;

    std::array<std::byte, 8> buffer{};
    const ConfigurationAccess access = fixture.access();

    CHECK_FALSE(empty.isUsable());
    CHECK(empty.read(access, Span<std::byte>(buffer)) == 0);
}

}  // TEST_SUITE("config.field-registry")
