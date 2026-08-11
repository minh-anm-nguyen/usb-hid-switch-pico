// Covers reading values out of a HID report body.
//
// Three classes of defect are what these tests exist for, because each one
// produces behaviour that looks like a hardware fault rather than a software
// one: reading past the end of a short report, sign-extending a value that was
// never signed, and mishandling a field that occupies the full width of the
// return type.

#include <doctest.h>

#include "hidswitch/core/hid/HidInterfaceProfile.hpp"
#include "hidswitch/core/hid/ReportValueExtractor.hpp"
#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace {

using namespace hidswitch::core::hid;
using hidswitch::util::Span;

/// A report body written as byte literals.
class Report {
public:
    Report(std::initializer_list<std::uint8_t> values) {
        storage_.reserve(values.size());
        for (const std::uint8_t value : values) {
            storage_.push_back(static_cast<std::byte>(value));
        }
    }

    [[nodiscard]] Span<const std::byte> span() const {
        return Span<const std::byte>(storage_.data(), storage_.size());
    }

private:
    std::vector<std::byte> storage_;
};

/// A located value, spelled out so each test states its own field layout.
constexpr ReportValueLocation locatedAt(std::uint16_t bitOffset, std::uint16_t bitCount,
                                        bool isSigned = false) {
    ReportValueLocation location;
    location.bitOffset = bitOffset;
    location.bitCount = bitCount;
    location.isSigned = isSigned;
    location.isPresent = true;
    return location;
}

}  // namespace

TEST_SUITE("hid.value-extractor") {

TEST_CASE("a byte-aligned field reads as itself") {
    const Report report{0x11, 0x22, 0x33};

    CHECK(readUnsignedValue(report.span(), locatedAt(0, 8)) == 0x11);
    CHECK(readUnsignedValue(report.span(), locatedAt(8, 8)) == 0x22);
    CHECK(readUnsignedValue(report.span(), locatedAt(16, 8)) == 0x33);
}

TEST_CASE("a sub-byte field is shifted and masked to its width") {
    // 0b1010'1100: three bits at offset 2 are 0b011, five bits at offset 3 are
    // 0b10101.
    const Report report{0xAC};

    CHECK(readUnsignedValue(report.span(), locatedAt(0, 3)) == 0b100);
    CHECK(readUnsignedValue(report.span(), locatedAt(2, 3)) == 0b011);
    CHECK(readUnsignedValue(report.span(), locatedAt(3, 5)) == 0b10101);
}

TEST_CASE("a field straddling a byte boundary is reassembled") {
    // Buttons at bit 5 spanning into the next byte, which is entirely ordinary
    // in descriptors that pack several small values together.
    const Report report{0xE0, 0x03};

    CHECK(readUnsignedValue(report.span(), locatedAt(5, 5)) == 0b11111);
    CHECK(readUnsignedValue(report.span(), locatedAt(4, 8)) == 0b00111110);
}

TEST_CASE("a sixteen-bit field is little-endian") {
    const Report report{0x34, 0x12};

    CHECK(readUnsignedValue(report.span(), locatedAt(0, 16)) == 0x1234);
}

TEST_CASE("a twelve-bit field spanning three bytes is assembled correctly") {
    // Twelve-bit axes appear on tablets and on mice that report high
    // resolution, and they never sit on a byte boundary for long.
    // The high nibble of the first byte supplies the low four bits, and the
    // whole second byte supplies the upper eight: 0xAB << 4 | 0xF.
    const Report report{0xF0, 0xAB, 0xCD};

    CHECK(readUnsignedValue(report.span(), locatedAt(4, 12)) == 0xABF);
}

TEST_CASE("a signed field is extended from its declared width") {
    SUBCASE("eight bits") {
        const Report report{0xFF};
        CHECK(readSignedValue(report.span(), locatedAt(0, 8)) == -1);
    }

    SUBCASE("eight bits, most negative") {
        const Report report{0x80};
        CHECK(readSignedValue(report.span(), locatedAt(0, 8)) == -128);
    }

    SUBCASE("sixteen bits") {
        const Report report{0x01, 0x80};
        CHECK(readSignedValue(report.span(), locatedAt(0, 16)) == -32767);
    }

    SUBCASE("four bits") {
        const Report report{0x0F};
        CHECK(readSignedValue(report.span(), locatedAt(0, 4)) == -1);
    }

    SUBCASE("a positive value is unaffected") {
        const Report report{0x7F};
        CHECK(readSignedValue(report.span(), locatedAt(0, 8)) == 127);
    }
}

TEST_CASE("an unsigned field with its top bit set stays positive") {
    // The defect this guards against turns a button byte with the eighth button
    // held into a negative number, and an absolute coordinate past half scale
    // into a coordinate off the left of the screen. Signedness is a property of
    // the field, recorded when the descriptor was read.
    const Report report{0xFF};

    CHECK(readUnsignedValue(report.span(), locatedAt(0, 8)) == 255);
    CHECK(readValue(report.span(), locatedAt(0, 8, false)) == 255);
    CHECK(readValue(report.span(), locatedAt(0, 8, true)) == -1);
}

TEST_CASE("an absolute coordinate above half scale is not mistaken for negative") {
    // A tablet reporting the right half of its surface: sixteen bits, unsigned,
    // logical maximum 32767. Values above 0x7FFF do occur on devices whose
    // range runs to 65535.
    const Report report{0x00, 0xC0};

    CHECK(readValue(report.span(), locatedAt(0, 16, false)) == 0xC000);
}

TEST_CASE("a full-width field is read without an undefined shift") {
    // Masking a thirty-two bit field with (1 << 32) - 1 is undefined, and on Arm
    // the shift produces one, so the mask becomes zero and the value vanishes.
    const Report report{0x78, 0x56, 0x34, 0x12};

    CHECK(readUnsignedValue(report.span(), locatedAt(0, 32)) == 0x12345678U);
    CHECK(readSignedValue(report.span(), locatedAt(0, 32)) == 0x12345678);
}

TEST_CASE("a full-width field with its top bit set reads back as negative") {
    const Report report{0xFF, 0xFF, 0xFF, 0xFF};

    CHECK(readUnsignedValue(report.span(), locatedAt(0, 32)) == 0xFFFFFFFFU);
    CHECK(readSignedValue(report.span(), locatedAt(0, 32)) == -1);
}

TEST_CASE("a report shorter than its descriptor promised reads as zero") {
    // The length of an arriving report is decided by the device, not by its
    // descriptor, and the two disagree often enough that this must be safe.
    const Report report{0xAA, 0xBB};

    SUBCASE("a field starting past the end") {
        CHECK(readUnsignedValue(report.span(), locatedAt(64, 8)) == 0);
    }

    SUBCASE("a field running past the end keeps the bits that arrived") {
        CHECK(readUnsignedValue(report.span(), locatedAt(8, 16)) == 0x00BB);
    }

    SUBCASE("an empty report") {
        CHECK(readUnsignedValue(Span<const std::byte>(), locatedAt(0, 8)) == 0);
    }
}

TEST_CASE("an absent or degenerate field reads as zero") {
    const Report report{0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

    SUBCASE("never defined by the descriptor") {
        const ReportValueLocation absent;
        CHECK(readUnsignedValue(report.span(), absent) == 0);
        CHECK(readValue(report.span(), absent) == 0);
    }

    SUBCASE("zero bits wide") {
        CHECK(readUnsignedValue(report.span(), locatedAt(0, 0)) == 0);
    }

    SUBCASE("wider than the return type") {
        // Bitmaps this wide exist, but they are read as usages rather than as a
        // number.
        CHECK(readUnsignedValue(report.span(), locatedAt(0, 40)) == 0);
    }
}

TEST_CASE("a bitmap yields the usage of every bit that is set") {
    // How an N-key rollover keyboard is read: bit position n stands for usage
    // firstUsage + n.
    const Report report{0b0000'0101, 0b0000'0010};
    std::array<std::uint8_t, 6> keys{};

    const std::size_t found =
        collectSetUsages(report.span(), locatedAt(0, 16), 0x04, Span<std::uint8_t>(keys));

    REQUIRE(found == 3);
    CHECK(keys[0] == 0x04);  // bit 0
    CHECK(keys[1] == 0x06);  // bit 2
    CHECK(keys[2] == 0x0D);  // bit 9
}

TEST_CASE("a bitmap not starting on a byte boundary is walked correctly") {
    // The matrix of an N-key rollover keyboard follows the modifier byte, and
    // some keyboards do not pad it to a byte boundary first.
    const Report report{0b1000'0000, 0b0000'0001};
    std::array<std::uint8_t, 4> keys{};

    const std::size_t found =
        collectSetUsages(report.span(), locatedAt(7, 9), 0x10, Span<std::uint8_t>(keys));

    REQUIRE(found == 2);
    CHECK(keys[0] == 0x10);  // bit 7 of the first byte
    CHECK(keys[1] == 0x11);  // bit 0 of the second
}

TEST_CASE("a bitmap with nothing set yields nothing") {
    const Report report{0x00, 0x00};
    std::array<std::uint8_t, 6> keys{};

    CHECK(collectSetUsages(report.span(), locatedAt(0, 16), 0x04, Span<std::uint8_t>(keys)) == 0);
}

TEST_CASE("more keys held than the destination can carry are truncated") {
    // Which is what a keyboard's own firmware does when more keys are held than
    // a boot report has room for.
    const Report report{0xFF, 0xFF};
    std::array<std::uint8_t, 6> keys{};

    const std::size_t found =
        collectSetUsages(report.span(), locatedAt(0, 16), 0x04, Span<std::uint8_t>(keys));

    CHECK(found == 6);
    CHECK(keys[5] == 0x09);
}

TEST_CASE("a bitmap running past a short report stops at the end") {
    // The descriptor claims 240 bits; two bytes arrived.
    const Report report{0xFF, 0xFF};
    std::array<std::uint8_t, 32> keys{};

    const std::size_t found =
        collectSetUsages(report.span(), locatedAt(0, 240), 0x04, Span<std::uint8_t>(keys));

    CHECK(found == 16);
}

TEST_CASE("usages beyond one byte are skipped rather than truncated") {
    // Keycodes travel as single bytes in the outgoing report, so a bitmap
    // claiming usages above that range has nothing representable to contribute,
    // and folding them back into range would report the wrong keys.
    const Report report{0xFF};
    std::array<std::uint8_t, 8> keys{};

    const std::size_t found =
        collectSetUsages(report.span(), locatedAt(0, 8), 0xFC, Span<std::uint8_t>(keys));

    CHECK(found == 4);
    CHECK(keys[0] == 0xFC);
    CHECK(keys[3] == 0xFF);
}

TEST_CASE("usage zero is skipped rather than filling a slot") {
    // On the keyboard page, usage zero is the code for "no key". A bit set
    // there reports nothing, and writing it out would consume a slot that a
    // real key then could not use.
    const Report report{0b0000'0111};
    std::array<std::uint8_t, 6> keys{};

    const std::size_t found =
        collectSetUsages(report.span(), locatedAt(0, 8), 0x00, Span<std::uint8_t>(keys));

    REQUIRE(found == 2);
    CHECK(keys[0] == 1);
    CHECK(keys[1] == 2);
}

TEST_CASE("collecting into no destination yields nothing") {
    const Report report{0xFF};

    CHECK(collectSetUsages(report.span(), locatedAt(0, 8), 0x04, Span<std::uint8_t>()) == 0);
}

TEST_CASE("a boot mouse report decodes to its three values") {
    // The whole point of the exercise, checked end to end against the layout
    // the boot mouse descriptor defines: buttons, then two signed deltas.
    const Report report{0b0000'0101, 0xFB, 0x0A};

    CHECK(readValue(report.span(), locatedAt(0, 8, false)) == 0b101);
    CHECK(readValue(report.span(), locatedAt(8, 8, true)) == -5);
    CHECK(readValue(report.span(), locatedAt(16, 8, true)) == 10);
}

}  // TEST_SUITE("hid.value-extractor")
