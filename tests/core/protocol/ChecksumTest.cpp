// Covers the two checksums the firmware relies on.
//
// Both are interoperability surfaces rather than internal details: the CRC-32
// stored beside a firmware image is verified by an external packaging tool, and
// the parity byte on each serial packet is verified by whatever firmware is
// running on the board at the other end of the cable. Both are therefore
// checked against published reference values, not merely against themselves.

#include <doctest.h>

#include "hidswitch/core/protocol/Checksum.hpp"
#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace {

using namespace hidswitch::core::protocol;
using hidswitch::util::Span;

/// Views a string literal as the bytes it is made of, so the well-known CRC
/// check vectors can be written out readably.
Span<const std::byte> bytesOf(std::string_view text) {
    return {reinterpret_cast<const std::byte*>(text.data()), text.size()};
}

}  // namespace

TEST_SUITE("protocol.checksum") {

TEST_CASE("CRC-32 matches the standard check vector") {
    // 0xCBF43926 over "123456789" is the published check value for this
    // polynomial, and is what zlib, Python's binascii and the firmware
    // packaging tool all produce.
    CHECK(crc32(bytesOf("123456789")) == 0xCBF43926U);
}

TEST_CASE("CRC-32 matches further reference values") {
    CHECK(crc32(bytesOf("")) == 0x00000000U);
    CHECK(crc32(bytesOf("a")) == 0xE8B7BE43U);
    CHECK(crc32(bytesOf("abc")) == 0x352441C2U);
    CHECK(crc32(bytesOf("The quick brown fox jumps over the lazy dog")) == 0x414FA339U);
}

TEST_CASE("the lookup table is derived at compile time") {
    // Entries fixed by the polynomial. If the derivation were ever wrong, every
    // checksum would be, so this is asserted during compilation as well.
    static_assert(detail::kCrc32Table[0] == 0x00000000U, "first table entry");
    static_assert(detail::kCrc32Table[1] == 0x77073096U, "second table entry");
    static_assert(detail::kCrc32Table[255] == 0x2D02EF8DU, "last table entry");
    static_assert(detail::kCrc32Table.size() == 256, "one entry per byte value");

    CHECK(detail::kCrc32Table[128] == 0xEDB88320U);
}

TEST_CASE("leading zero bytes change the result") {
    // The all-ones starting state exists for exactly this reason: with a zero
    // start, any number of leading zero bytes would be invisible, and a blank
    // flash page would check out as valid.
    const std::array<std::byte, 1> oneZero{std::byte{0}};
    const std::array<std::byte, 2> twoZeros{std::byte{0}, std::byte{0}};

    CHECK(crc32(Span<const std::byte>(oneZero)) != crc32(Span<const std::byte>(twoZeros)));
}

TEST_CASE("feeding bytes one at a time matches feeding the buffer whole") {
    // The firmware transfer path has no choice but to accumulate incrementally:
    // an image arrives four bytes per serial packet.
    const std::array<std::byte, 5> data{std::byte{0x01}, std::byte{0x02}, std::byte{0x03},
                                        std::byte{0xFE}, std::byte{0xFF}};

    Crc32 incremental;
    for (const std::byte value : data) {
        incremental.update(value);
    }

    CHECK(incremental.digest() == crc32(Span<const std::byte>(data)));
}

TEST_CASE("a checksum resumes from a stored intermediate state") {
    const std::array<std::byte, 4> firstHalf{std::byte{'d'}, std::byte{'e'}, std::byte{'s'},
                                             std::byte{'k'}};
    const std::array<std::byte, 4> secondHalf{std::byte{'h'}, std::byte{'o'}, std::byte{'p'},
                                              std::byte{'!'}};

    Crc32 running;
    running.update(Span<const std::byte>(firstHalf));

    // Only the un-complemented state may be carried across; the digest has the
    // final complement already applied and cannot be continued from.
    Crc32 resumed = Crc32::resumeFrom(running.state());
    resumed.update(Span<const std::byte>(secondHalf));

    Crc32 continuous;
    continuous.update(Span<const std::byte>(firstHalf));
    continuous.update(Span<const std::byte>(secondHalf));

    CHECK(resumed.digest() == continuous.digest());
}

TEST_CASE("resetting returns a checksum to its starting state") {
    Crc32 checksum;
    checksum.update(bytesOf("noise"));
    checksum.reset();
    checksum.update(bytesOf("123456789"));

    CHECK(checksum.digest() == 0xCBF43926U);
    CHECK(Crc32().state() == Crc32::kInitialState);
}

TEST_CASE("the packet parity byte folds every byte of the payload") {
    const std::array<std::byte, 4> payload{std::byte{0x0F}, std::byte{0xF0}, std::byte{0xAA},
                                           std::byte{0x55}};

    CHECK(xorChecksum(Span<const std::byte>(payload)) == std::byte{0x00});
}

TEST_CASE("the parity byte of an empty payload is zero") {
    CHECK(xorChecksum(Span<const std::byte>()) == std::byte{0x00});
}

TEST_CASE("the parity byte detects any single flipped bit") {
    // The limit of what a parity byte can promise, and the reason it is used
    // only where framing errors dominate: it catches every one-bit change, but
    // a matched pair of flips in the same bit position cancels out.
    std::array<std::byte, 8> payload{std::byte{0x11}, std::byte{0x22}, std::byte{0x33},
                                     std::byte{0x44}, std::byte{0x55}, std::byte{0x66},
                                     std::byte{0x77}, std::byte{0x88}};
    const std::byte original = xorChecksum(Span<const std::byte>(payload));

    for (std::size_t index = 0; index < payload.size(); ++index) {
        for (unsigned bit = 0; bit < 8U; ++bit) {
            const std::byte saved = payload[index];
            payload[index] ^= static_cast<std::byte>(1U << bit);

            CHECK(xorChecksum(Span<const std::byte>(payload)) != original);

            payload[index] = saved;
        }
    }
}

TEST_CASE("the parity byte is computable during compilation") {
    constexpr std::array<std::byte, 3> payload{std::byte{0x01}, std::byte{0x02}, std::byte{0x04}};
    static_assert(xorChecksum(Span<const std::byte>(payload)) == std::byte{0x07},
                  "the parity byte must be a constant expression");
}

}  // TEST_SUITE("protocol.checksum")
