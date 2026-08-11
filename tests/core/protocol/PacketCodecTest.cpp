// Covers the framing of messages on the board-to-board link.
//
// This is the compatibility surface of the whole project. A board running this
// firmware has to interoperate with a board running the original one, so the
// tests below are written against byte sequences taken from that format rather
// than against whatever this implementation happens to produce. If a change
// here breaks one of those sequences, it breaks a cable in the field.

#include <doctest.h>

#include "hidswitch/core/protocol/LinkPacket.hpp"
#include "hidswitch/core/protocol/PacketCodec.hpp"
#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace {

using namespace hidswitch::core::protocol;
using hidswitch::util::Span;

/// Builds a byte array from integer literals, so expected frames read as the
/// hex dumps they are compared against.
template <typename... Values>
constexpr std::array<std::byte, sizeof...(Values)> frameBytes(Values... values) {
    return {static_cast<std::byte>(values)...};
}

}  // namespace

TEST_SUITE("protocol.codec") {

TEST_CASE("the frame layout matches the wire format") {
    // Twelve bytes: two of preamble, one of type, eight of payload, one of
    // parity. Every offset the codec uses is derived from these, so pinning
    // them pins the layout.
    static_assert(PacketCodec::kFrameSize == 12, "twelve bytes on the wire");
    static_assert(PacketCodec::kPreambleSize == 2, "two preamble bytes");
    static_assert(PacketCodec::kTypeOffset == 2, "the type follows the preamble");
    static_assert(PacketCodec::kPayloadOffset == 3, "the payload follows the type");
    static_assert(PacketCodec::kChecksumOffset == 11, "the parity byte is last");
    static_assert(LinkPacket::kPayloadSize == 8, "eight payload bytes");

    CHECK(PacketCodec::kFrameSize == 12);
}

TEST_CASE("a heartbeat encodes to the expected bytes") {
    // The periodic message each board emits: firmware version at payload offset
    // 0, currently selected output at offset 4.
    LinkPacket packet(LinkMessageType::Heartbeat);
    packet.writeAt<std::uint16_t>(0, 0x00B2);
    packet.writeAt<std::uint16_t>(4, 1);

    const auto expected = frameBytes(0xAA, 0x55, 0x0C, 0xB2, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
                                     0x00, 0xB3);

    CHECK(PacketCodec::encode(packet) == expected);
}

TEST_CASE("a keyboard report encodes to the expected bytes") {
    // The payload is a boot-protocol report: modifier, a reserved byte, then up
    // to six keycodes. Left shift held with the 'a' key down.
    const auto report = frameBytes(0x02, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00);
    const LinkPacket packet = LinkPacket::ofBytes(LinkMessageType::KeyboardReport,
                                                  Span<const std::byte>(report));

    const auto expected = frameBytes(0xAA, 0x55, 0x01, 0x02, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00,
                                     0x00, 0x06);

    CHECK(PacketCodec::encode(packet) == expected);
}

TEST_CASE("a mouse report encodes to the expected bytes") {
    // Buttons, then absolute x and y as sixteen-bit values, then wheel, pan and
    // the flag distinguishing absolute from relative movement.
    const auto report = frameBytes(0x00, 0x00, 0x10, 0x00, 0x08, 0x00, 0x00, 0x00);
    const LinkPacket packet = LinkPacket::ofBytes(LinkMessageType::MouseReport,
                                                  Span<const std::byte>(report));

    const auto expected = frameBytes(0xAA, 0x55, 0x02, 0x00, 0x00, 0x10, 0x00, 0x08, 0x00, 0x00,
                                     0x00, 0x18);

    CHECK(PacketCodec::encode(packet) == expected);
}

TEST_CASE("a single-byte message encodes to the expected bytes") {
    // Switch lock being turned on: one meaningful byte, seven zeroes, and a
    // parity byte that therefore equals it.
    const LinkPacket packet = LinkPacket::ofFlag(LinkMessageType::SwitchLock, true);

    const auto expected = frameBytes(0xAA, 0x55, 0x07, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                     0x00, 0x01);

    CHECK(PacketCodec::encode(packet) == expected);
}

TEST_CASE("the parity byte covers the payload but not the type") {
    // Two packets differing only in type produce the same parity byte. This is
    // how the original defines the checksum, and changing it would make every
    // packet unreadable to a board running that firmware.
    const auto payload = frameBytes(0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88);
    const auto first = PacketCodec::encode(
        LinkPacket::ofBytes(LinkMessageType::SwitchLock, Span<const std::byte>(payload)));
    const auto second = PacketCodec::encode(
        LinkPacket::ofBytes(LinkMessageType::GamingMode, Span<const std::byte>(payload)));

    CHECK(first[PacketCodec::kChecksumOffset] == second[PacketCodec::kChecksumOffset]);
    CHECK(first[PacketCodec::kTypeOffset] != second[PacketCodec::kTypeOffset]);
}

TEST_CASE("every packet round-trips through the wire format") {
    LinkPacket original(LinkMessageType::SetConfigurationValue);
    original.writeAt<std::uint8_t>(0, 42);
    original.writeAt<std::uint32_t>(1, 0xDEADBEEFU);

    const PacketCodec::Frame frame = PacketCodec::encode(original);
    const auto decoded = PacketCodec::decode(Span<const std::byte>(frame));

    REQUIRE(decoded.has_value());
    CHECK(decoded->type() == LinkMessageType::SetConfigurationValue);
    CHECK(decoded->readAt<std::uint8_t>(0) == 42);
    CHECK(decoded->readAt<std::uint32_t>(1) == 0xDEADBEEFU);
    CHECK(*decoded == original);
}

TEST_CASE("a payload containing the preamble still round-trips") {
    // The preamble is not escaped, so these bytes do occur inside payloads.
    // Nothing about encoding or decoding a complete frame is affected; it is
    // only the framer's scan that has to cope, which is why the parity byte
    // exists to reject the false positives it will find.
    const auto payload = frameBytes(0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55);
    const LinkPacket original = LinkPacket::ofBytes(LinkMessageType::MouseReport,
                                                    Span<const std::byte>(payload));

    const PacketCodec::Frame frame = PacketCodec::encode(original);
    const auto decoded = PacketCodec::decode(Span<const std::byte>(frame));

    REQUIRE(decoded.has_value());
    CHECK(*decoded == original);
}

TEST_CASE("decoding rejects a frame that is too short") {
    const auto truncated = frameBytes(0xAA, 0x55, 0x0C, 0x00, 0x00);

    CHECK_FALSE(PacketCodec::decode(Span<const std::byte>(truncated)).has_value());
    CHECK_FALSE(PacketCodec::decode(Span<const std::byte>()).has_value());
}

TEST_CASE("decoding rejects a frame without the preamble") {
    PacketCodec::Frame frame = PacketCodec::encode(LinkPacket(LinkMessageType::Heartbeat));

    SUBCASE("first preamble byte wrong") {
        frame[0] = std::byte{0xAB};
        CHECK_FALSE(PacketCodec::decode(Span<const std::byte>(frame)).has_value());
    }

    SUBCASE("second preamble byte wrong") {
        frame[1] = std::byte{0x54};
        CHECK_FALSE(PacketCodec::decode(Span<const std::byte>(frame)).has_value());
    }
}

TEST_CASE("decoding rejects a frame whose parity byte disagrees") {
    LinkPacket packet(LinkMessageType::MouseReport);
    packet.writeAt<std::uint16_t>(0, 1234);

    SUBCASE("a corrupted payload byte") {
        PacketCodec::Frame frame = PacketCodec::encode(packet);
        frame[PacketCodec::kPayloadOffset] ^= std::byte{0x01};

        CHECK_FALSE(PacketCodec::decode(Span<const std::byte>(frame)).has_value());
    }

    SUBCASE("a corrupted parity byte") {
        PacketCodec::Frame frame = PacketCodec::encode(packet);
        frame[PacketCodec::kChecksumOffset] ^= std::byte{0x80};

        CHECK_FALSE(PacketCodec::decode(Span<const std::byte>(frame)).has_value());
    }
}

TEST_CASE("decoding accepts a type this build has no name for") {
    // "Corrupt" and "newer than us" are different problems. The codec only
    // judges framing; deciding what to do with an unhandled type is the
    // dispatcher's job, and it needs to see the packet to do that.
    auto frame = frameBytes(0xAA, 0x55, 0xFE, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                            0x01);
    const auto decoded = PacketCodec::decode(Span<const std::byte>(frame));

    REQUIRE(decoded.has_value());
    CHECK(static_cast<std::uint8_t>(decoded->type()) == 0xFE);
    CHECK(describe(decoded->type()) == "unrecognised");
}

TEST_CASE("encoding into caller storage refuses a destination that is too small") {
    std::array<std::byte, PacketCodec::kFrameSize - 1> tooSmall{};

    CHECK_FALSE(PacketCodec::encodeInto(LinkPacket(LinkMessageType::Reboot),
                                        Span<std::byte>(tooSmall)));
    CHECK(static_cast<unsigned>(tooSmall[0]) == 0);
}

TEST_CASE("encoding into caller storage writes the same frame") {
    // The transmit path writes straight into the DMA buffer rather than through
    // a temporary, so the two encoders must not diverge.
    std::array<std::byte, 16> buffer{};
    const LinkPacket packet = LinkPacket::ofByte(LinkMessageType::SelectOutput, std::byte{1});

    REQUIRE(PacketCodec::encodeInto(packet, Span<std::byte>(buffer)));

    const PacketCodec::Frame reference = PacketCodec::encode(packet);

    for (std::size_t index = 0; index < PacketCodec::kFrameSize; ++index) {
        CHECK(buffer[index] == reference[index]);
    }
}

TEST_CASE("a payload longer than one packet is truncated, not overflowed") {
    const auto oversized = frameBytes(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12);
    const LinkPacket packet = LinkPacket::ofBytes(LinkMessageType::ProxyToPeer,
                                                  Span<const std::byte>(oversized));

    CHECK(packet.byteAt(7) == std::byte{8});
    CHECK(packet.payload().size() == LinkPacket::kPayloadSize);
}

TEST_CASE("a payload shorter than one packet leaves the rest zero") {
    const auto shortSource = frameBytes(0xEE, 0xFF);
    const LinkPacket packet = LinkPacket::ofBytes(LinkMessageType::SyncScreenBorders,
                                                  Span<const std::byte>(shortSource));

    CHECK(packet.byteAt(0) == std::byte{0xEE});
    CHECK(packet.byteAt(1) == std::byte{0xFF});
    CHECK(packet.byteAt(2) == std::byte{0x00});
    CHECK(packet.byteAt(7) == std::byte{0x00});
}

TEST_CASE("payload access past the end is defined") {
    // Offsets reach these accessors from handlers keyed on a type byte that
    // arrived over a wire, so an out-of-range offset must not be undefined
    // behaviour.
    const LinkPacket packet = LinkPacket::ofByte(LinkMessageType::Screensaver, std::byte{2});

    CHECK(packet.byteAt(99) == std::byte{0});
    CHECK(packet.readAt<std::uint32_t>(6) == 0);
    CHECK_FALSE(packet.flagAt(50));
}

TEST_CASE("a packet carries a fixed-layout object whole") {
    struct BorderExtent {
        std::int32_t top;
        std::int32_t bottom;
    };

    const BorderExtent sent{120, 1080};
    const LinkPacket packet = LinkPacket::ofObject(LinkMessageType::SyncScreenBorders, sent);

    const PacketCodec::Frame frame = PacketCodec::encode(packet);
    const auto decoded = PacketCodec::decode(Span<const std::byte>(frame));
    REQUIRE(decoded.has_value());

    BorderExtent received{};
    REQUIRE(decoded->readObject(received));
    CHECK(received.top == 120);
    CHECK(received.bottom == 1080);
}

TEST_CASE("a packet without a payload is all zeroes") {
    const LinkPacket packet(LinkMessageType::Reboot);

    for (const std::byte value : packet.payload()) {
        CHECK(value == std::byte{0});
    }

    CHECK(packet.type() == LinkMessageType::Reboot);
}

TEST_CASE("message types keep the numeric values the wire format fixes") {
    // These codes are exchanged with boards running other builds, so they are
    // not free to change.
    CHECK(static_cast<std::uint8_t>(LinkMessageType::None) == 0);
    CHECK(static_cast<std::uint8_t>(LinkMessageType::KeyboardReport) == 1);
    CHECK(static_cast<std::uint8_t>(LinkMessageType::MouseReport) == 2);
    CHECK(static_cast<std::uint8_t>(LinkMessageType::SelectOutput) == 3);
    CHECK(static_cast<std::uint8_t>(LinkMessageType::EnterFirmwareUpgrade) == 4);
    CHECK(static_cast<std::uint8_t>(LinkMessageType::Heartbeat) == 12);
    CHECK(static_cast<std::uint8_t>(LinkMessageType::SystemControl) == 15);
    CHECK(static_cast<std::uint8_t>(LinkMessageType::SaveConfiguration) == 18);
    CHECK(static_cast<std::uint8_t>(LinkMessageType::ProxyToPeer) == 23);
    CHECK(static_cast<std::uint8_t>(LinkMessageType::FirmwareBytesResponse) == 25);
}

TEST_CASE("message types have readable names") {
    CHECK(describe(LinkMessageType::KeyboardReport) == "keyboard-report");
    CHECK(describe(LinkMessageType::GetAllConfigurationValues) == "get-all-configuration-values");
}

}  // TEST_SUITE("protocol.codec")
